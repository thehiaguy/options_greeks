#include "og/implied_vol.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "og/black_scholes.hpp"

namespace og::iv {

namespace {

constexpr double kVolLo = 1e-9;   // ~0% vol
constexpr double kVolHi = 5.0;    // 500% vol — covers any realistic quote
constexpr double kTwoPi = 6.283185307179586476925286766559;

}  // namespace

Result solve(double market_price, const OptionContract& c, const MarketInputs& m,
             double tol, int max_iter) {
    Result res;

    // No volatility to imply once the option has expired.
    if (c.expiry <= 0.0 || m.spot <= 0.0 || c.strike <= 0.0) return res;

    const double df_r = std::exp(-m.rate * c.expiry);
    const double df_q = std::exp(-m.dividend * c.expiry);

    // No-arbitrage bounds. Price is strictly increasing in vol, from the
    // discounted-intrinsic floor (vol -> 0) up to the asset/strike ceiling
    // (vol -> inf). Anything outside has no implied vol.
    const double lower = std::max(phi(c.type) * (m.spot * df_q - c.strike * df_r), 0.0);
    const double upper = (c.type == OptionType::Call) ? m.spot * df_q : c.strike * df_r;
    const double price_tol = 1e-12 * std::max(1.0, upper);
    if (market_price < lower - price_tol || market_price > upper + price_tol) {
        return res;  // outside bounds: not converged, vol left at 0
    }

    // Price (and vega) of the European model at a trial vol.
    OptionContract euro = c;
    euro.style = ExerciseStyle::European;
    MarketInputs trial = m;
    auto eval = [&](double sigma) {
        trial.volatility = sigma;
        PriceResult r = bs::price_greeks(euro, trial);
        return std::pair<double, double>(r.price - market_price, r.greeks.vega);  // f, f'
    };

    double lo = kVolLo, hi = kVolHi;
    double f_lo = eval(lo).first;
    double f_hi = eval(hi).first;

    // Snap to a boundary if the target sits at the very edge of the bracket.
    if (f_lo >= 0.0) { res.vol = lo; res.converged = true; return res; }
    if (f_hi <= 0.0) { res.vol = hi; res.converged = (f_hi > -price_tol); return res; }

    // Brenner-Subrahmanyam closed-form ATM approximation as the initial guess,
    // clamped into the bracket.
    double x = std::sqrt(kTwoPi / c.expiry) * market_price / m.spot;
    x = std::clamp(x, lo, hi);

    double dx_old = hi - lo;
    double dx = dx_old;
    auto [f, vega] = eval(x);

    for (int i = 0; i < max_iter; ++i) {
        res.iterations = i + 1;

        // Decide between a Newton step and a bisection step. Bisect when Newton
        // would leave the bracket, or when it is not decreasing the interval
        // fast enough (the classic rtsafe guard), or when vega is too small.
        bool newton_out_of_range =
            ((x - hi) * vega - f) * ((x - lo) * vega - f) > 0.0;
        bool newton_too_slow = std::fabs(2.0 * f) > std::fabs(dx_old * vega);
        if (!std::isfinite(vega) || std::fabs(vega) < 1e-12 ||
            newton_out_of_range || newton_too_slow) {
            // Bisection.
            dx_old = dx;
            dx = 0.5 * (hi - lo);
            x = lo + dx;
        } else {
            // Newton.
            dx_old = dx;
            dx = f / vega;
            x -= dx;
        }

        if (std::fabs(dx) < tol) {
            res.vol = x;
            res.converged = true;
            return res;
        }

        std::tie(f, vega) = eval(x);

        // Maintain the bracket around the sign change.
        if (f < 0.0)
            lo = x;
        else
            hi = x;

        if (std::fabs(f) < price_tol) {
            res.vol = x;
            res.converged = true;
            return res;
        }
    }

    // Out of iterations: return the best bracket midpoint, flagged unconverged.
    res.vol = x;
    return res;
}

double implied_vol(double market_price, const OptionContract& c, const MarketInputs& m) {
    Result r = solve(market_price, c, m);
    return r.converged ? r.vol : std::numeric_limits<double>::quiet_NaN();
}

}  // namespace og::iv
