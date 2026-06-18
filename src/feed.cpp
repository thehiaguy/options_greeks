#include "og/feed.hpp"

#include <algorithm>
#include <cmath>

namespace og::feed {

SimulatedFeed::SimulatedFeed(SimConfig cfg)
    : cfg_(cfg), state_(cfg.initial), gen_(cfg.seed) {
    if (state_.volatility <= 0.0) state_.volatility = cfg_.vol_mean;
}

MarketInputs SimulatedFeed::advance(double dt_real_seconds) {
    if (dt_real_seconds <= 0.0) return state_;

    // Map real seconds onto simulated trading-years.
    const double dt = cfg_.clock_accel * dt_real_seconds;
    const double sqrt_dt = std::sqrt(dt);
    elapsed_ += dt;

    // Spot: exact GBM step (lognormal), so no discretisation bias regardless of
    // step size: S_{t+dt} = S_t * exp((mu - 0.5 sv^2) dt + sv sqrt(dt) Z).
    const double sv = cfg_.spot_vol;
    double z_spot = norm_(gen_);
    state_.spot *= std::exp((cfg_.real_world_drift - 0.5 * sv * sv) * dt + sv * sqrt_dt * z_spot);

    // Implied vol: mean-reverting OU step, then clamp to a sane band so the
    // pricer never sees a non-positive or explosive vol.
    double z_vol = norm_(gen_);
    state_.volatility += cfg_.vol_reversion * (cfg_.vol_mean - state_.volatility) * dt +
                         cfg_.vol_of_vol * sqrt_dt * z_vol;
    state_.volatility = std::clamp(state_.volatility, 0.01, 3.0);

    return state_;
}

CallbackFeed::CallbackFeed(Source src, std::string label)
    : src_(std::move(src)), label_(std::move(label)) {
    if (src_) state_ = src_();
}

MarketInputs CallbackFeed::advance(double dt_real_seconds) {
    if (dt_real_seconds > 0.0) {
        // Real feeds decay in real calendar time.
        elapsed_ += dt_real_seconds / (365.25 * 24.0 * 3600.0);
    }
    if (src_) state_ = src_();
    return state_;
}

}  // namespace og::feed
