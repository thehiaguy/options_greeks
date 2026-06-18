#include "og/monte_carlo.hpp"

#include <algorithm>
#include <cmath>
#include <random>
#include <utility>

#include "og/math.hpp"

namespace og::mc {

namespace {

struct Estimate {
    double price = 0.0;
    double std_error = 0.0;
};

bool is_degenerate(const OptionContract& c, const MarketInputs& m) {
    return c.expiry <= 0.0 || m.volatility <= 0.0 || m.spot <= 0.0 || c.strike <= 0.0;
}

PriceResult degenerate_result(const OptionContract& c, const MarketInputs& m) {
    PriceResult out;
    out.method = Method::MonteCarlo;
    double T = std::max(c.expiry, 0.0);
    double df_r = std::exp(-m.rate * T);
    double df_q = std::exp(-m.dividend * T);
    double fwd = m.spot * df_q / df_r;
    out.price = df_r * std::max(phi(c.type) * (fwd - c.strike), 0.0);
    bool in_money = phi(c.type) * (m.spot - c.strike) > 0.0;
    out.greeks.delta = in_money ? phi(c.type) * df_q : 0.0;
    return out;
}

// One full simulation. Re-seeds the generator from cfg.seed every call, so two
// simulations with bumped inputs share the same underlying normals (common
// random numbers) — essential for low-variance finite-difference Greeks.
Estimate simulate(const OptionContract& c, const MarketInputs& m, const Config& cfg) {
    const double T = c.expiry;
    const double drift = (m.rate - m.dividend - 0.5 * m.volatility * m.volatility) * T;
    const double vol_sqrtT = m.volatility * std::sqrt(T);
    const double disc = std::exp(-m.rate * T);
    const double s = phi(c.type);
    const double ctrl_mean = m.spot * std::exp(-m.dividend * T);  // E[ disc * S_T ]

    std::mt19937_64 gen(cfg.seed);
    std::uniform_real_distribution<double> uni(0.0, 1.0);

    const long M = std::max(1L, cfg.num_paths);

    // Running sums for the payoff Y and the control X = disc * S_T.
    double sum_y = 0, sum_x = 0, sum_yy = 0, sum_xx = 0, sum_xy = 0;

    auto eval = [&](double z) -> std::pair<double, double> {
        double st = m.spot * std::exp(drift + vol_sqrtT * z);
        double payoff = disc * std::max(s * (st - c.strike), 0.0);
        double control = disc * st;
        return {payoff, control};
    };

    for (long i = 0; i < M; ++i) {
        double u = uni(gen);
        u = std::min(std::max(u, 1e-15), 1.0 - 1e-15);  // keep the quantile finite
        double z = math::norm_inv_cdf(u);

        double y, x;
        if (cfg.antithetic) {
            auto [yp, xp] = eval(z);
            auto [yn, xn] = eval(-z);
            y = 0.5 * (yp + yn);
            x = 0.5 * (xp + xn);
        } else {
            std::tie(y, x) = eval(z);
        }
        sum_y += y;
        sum_x += x;
        sum_yy += y * y;
        sum_xx += x * x;
        sum_xy += x * y;
    }

    const double mean_y = sum_y / M;
    const double mean_x = sum_x / M;
    double price = mean_y;
    double var_adj;

    if (M > 1) {
        double var_y = (sum_yy - M * mean_y * mean_y) / (M - 1);
        if (cfg.control_variate) {
            double var_x = (sum_xx - M * mean_x * mean_x) / (M - 1);
            double cov_xy = (sum_xy - M * mean_x * mean_y) / (M - 1);
            if (var_x > 0.0) {
                // Optimal regression coefficient beta* = Cov(Y,X)/Var(X).
                double beta = cov_xy / var_x;
                price = mean_y - beta * (mean_x - ctrl_mean);
                // Var(Y - beta X) = Var(Y)(1 - corr^2); never below zero.
                var_adj = std::max(var_y - cov_xy * cov_xy / var_x, 0.0);
            } else {
                var_adj = var_y;
            }
        } else {
            var_adj = var_y;
        }
    } else {
        var_adj = 0.0;
    }

    Estimate est;
    est.price = price;
    est.std_error = std::sqrt(var_adj / M);
    return est;
}

}  // namespace

PriceResult Pricer::price(const OptionContract& c, const MarketInputs& m) const {
    if (is_degenerate(c, m)) return degenerate_result(c, m);
    Estimate e = simulate(c, m, cfg_);
    PriceResult out;
    out.method = Method::MonteCarlo;
    out.price = e.price;
    out.std_error = e.std_error;
    return out;
}

PriceResult Pricer::price_greeks(const OptionContract& c, const MarketInputs& m) const {
    if (is_degenerate(c, m)) return degenerate_result(c, m);

    Estimate base = simulate(c, m, cfg_);
    PriceResult out;
    out.method = Method::MonteCarlo;
    out.price = base.price;
    out.std_error = base.std_error;

    auto price_at = [&](const OptionContract& cc, const MarketInputs& mm) {
        return simulate(cc, mm, cfg_).price;
    };

    // Spot: reuse three evaluations for both delta and gamma.
    const double h_s = std::max(1e-2 * m.spot, 1e-4);
    MarketInputs s_up = m, s_dn = m;
    s_up.spot += h_s;
    s_dn.spot -= h_s;
    double p_up = price_at(c, s_up);
    double p_dn = price_at(c, s_dn);
    out.greeks.delta = (p_up - p_dn) / (2.0 * h_s);
    out.greeks.gamma = (p_up - 2.0 * base.price + p_dn) / (h_s * h_s);

    // Vega.
    const double h_v = 1e-3;
    MarketInputs v_up = m, v_dn = m;
    v_up.volatility += h_v;
    v_dn.volatility -= h_v;
    out.greeks.vega = (price_at(c, v_up) - price_at(c, v_dn)) / (2.0 * h_v);

    // Rho.
    const double h_r = 1e-4;
    MarketInputs r_up = m, r_dn = m;
    r_up.rate += h_r;
    r_dn.rate -= h_r;
    out.greeks.rho = (price_at(c, r_up) - price_at(c, r_dn)) / (2.0 * h_r);

    // Theta = dV/dt (calendar) = -dV/dT.
    const double h_t = std::min(1e-3, 0.5 * c.expiry);
    OptionContract t_up = c, t_dn = c;
    t_up.expiry += h_t;
    t_dn.expiry -= h_t;
    out.greeks.theta = -(price_at(t_up, m) - price_at(t_dn, m)) / (2.0 * h_t);

    return out;
}

}  // namespace og::mc
