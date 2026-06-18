#include "og/binomial.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace og::binomial {

namespace {

// Values and spots at the first lattice nodes, captured during the backward
// sweep so delta/gamma/theta cost nothing extra.
struct TreeProbe {
    double f0 = 0;                    // option value at the root
    double f_u = 0, f_d = 0;         // values one step out
    double f_uu = 0, f_ud = 0, f_dd = 0;  // values two steps out
    double su = 0, sd = 0;           // spots one step out
    double su2 = 0, sd2 = 0;         // spots two steps out
    double dt = 0;
};

double price_core(const OptionContract& c, const MarketInputs& m, int steps,
                  TreeProbe* probe) {
    steps = std::max(steps, 2);  // need two steps to read gamma
    const double dt = c.expiry / steps;

    // CRR parameters. u*d = 1 keeps the tree recombining and centred on spot.
    const double u = std::exp(m.volatility * std::sqrt(dt));
    const double d = 1.0 / u;
    const double u2 = u * u;
    const double growth = std::exp((m.rate - m.dividend) * dt);
    double p = (growth - d) / (u - d);
    // Defensive clamp: for pathologically low vol relative to drift the
    // risk-neutral probability can leave [0,1] and inject lattice arbitrage.
    p = std::clamp(p, 0.0, 1.0);
    const double disc = std::exp(-m.rate * dt);
    const double s = phi(c.type);
    const bool american = (c.style == ExerciseStyle::American);

    // Terminal payoffs. Node j (0..steps) corresponds to spot S*u^(2j-steps).
    std::vector<double> v(steps + 1);
    double spot_j = m.spot * std::pow(u, -steps);
    for (int j = 0; j <= steps; ++j) {
        v[j] = std::max(s * (spot_j - c.strike), 0.0);
        spot_j *= u2;
    }

    // Backward induction, O(steps) memory.
    for (int step = steps - 1; step >= 0; --step) {
        double spot = m.spot * std::pow(u, -step);
        for (int j = 0; j <= step; ++j) {
            double cont = disc * (p * v[j + 1] + (1.0 - p) * v[j]);
            if (american) {
                double exercise = std::max(s * (spot - c.strike), 0.0);
                cont = std::max(cont, exercise);
            }
            v[j] = cont;
            spot *= u2;
        }
        if (probe && step == 2) {
            probe->f_uu = v[2];
            probe->f_ud = v[1];  // centre node: spot is exactly S
            probe->f_dd = v[0];
            probe->su2 = m.spot * u2;
            probe->sd2 = m.spot / u2;
        }
        if (probe && step == 1) {
            probe->f_u = v[1];
            probe->f_d = v[0];
            probe->su = m.spot * u;
            probe->sd = m.spot * d;
        }
    }

    if (probe) {
        probe->f0 = v[0];
        probe->dt = dt;
    }
    return v[0];
}

bool is_degenerate(const OptionContract& c, const MarketInputs& m) {
    return c.expiry <= 0.0 || m.volatility <= 0.0 || m.spot <= 0.0 || c.strike <= 0.0;
}

PriceResult degenerate_result(const OptionContract& c, const MarketInputs& m) {
    PriceResult out;
    out.method = Method::Binomial;
    double T = std::max(c.expiry, 0.0);
    double df_r = std::exp(-m.rate * T);
    double df_q = std::exp(-m.dividend * T);
    double fwd = m.spot * df_q / df_r;
    out.price = df_r * std::max(phi(c.type) * (fwd - c.strike), 0.0);
    bool in_money = phi(c.type) * (m.spot - c.strike) > 0.0;
    out.greeks.delta = in_money ? phi(c.type) * df_q : 0.0;
    return out;
}

}  // namespace

double price(const OptionContract& c, const MarketInputs& m, int steps) {
    if (is_degenerate(c, m)) return degenerate_result(c, m).price;
    return price_core(c, m, steps, nullptr);
}

PriceResult price_greeks(const OptionContract& c, const MarketInputs& m, int steps) {
    if (is_degenerate(c, m)) return degenerate_result(c, m);

    PriceResult out;
    out.method = Method::Binomial;

    TreeProbe pr;
    out.price = price_core(c, m, steps, &pr);

    // Delta and gamma from a centred quotient over the first two layers.
    out.greeks.delta = (pr.f_u - pr.f_d) / (pr.su - pr.sd);
    double slope_up = (pr.f_uu - pr.f_ud) / (pr.su2 - m.spot);
    double slope_dn = (pr.f_ud - pr.f_dd) / (m.spot - pr.sd2);
    out.greeks.gamma = (slope_up - slope_dn) / (0.5 * (pr.su2 - pr.sd2));

    // Theta (per year): the centre node two steps out has the same spot as the
    // root but 2*dt less time, so the difference quotient is dV/dt directly.
    out.greeks.theta = (pr.f_ud - pr.f0) / (2.0 * pr.dt);

    // Vega and rho via central differences. The same step count is reused so
    // the O(1/N) lattice bias is common-mode and largely cancels.
    const double dvol = 0.01;     // 1 vol point
    MarketInputs up_vol = m, dn_vol = m;
    up_vol.volatility += dvol;
    dn_vol.volatility -= dvol;
    out.greeks.vega =
        (price_core(c, up_vol, steps, nullptr) - price_core(c, dn_vol, steps, nullptr)) /
        (2.0 * dvol);

    const double dr = 1e-4;
    MarketInputs up_r = m, dn_r = m;
    up_r.rate += dr;
    dn_r.rate -= dr;
    out.greeks.rho =
        (price_core(c, up_r, steps, nullptr) - price_core(c, dn_r, steps, nullptr)) /
        (2.0 * dr);

    // vanna/volga are not extracted from the lattice (second-order lattice
    // finite differences are too noisy to be useful); left at zero.
    return out;
}

}  // namespace og::binomial
