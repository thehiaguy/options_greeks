// Market-data feed abstraction.
//
// The engine prices against a MarketInputs snapshot; a MarketFeed is whatever
// produces a stream of those snapshots over time. The default SimulatedFeed
// evolves the market with a stochastic model so the demo is self-contained and
// reproducible. CallbackFeed is the seam for plugging in a real provider.
#pragma once

#include <cstdint>
#include <functional>
#include <random>
#include <string>

#include "og/types.hpp"

namespace og::feed {

class MarketFeed {
public:
    virtual ~MarketFeed() = default;

    // Advance internal state by dt_real seconds of wall-clock time and return
    // the new market snapshot.
    virtual MarketInputs advance(double dt_real_seconds) = 0;
    virtual MarketInputs current() const = 0;

    // Simulated trading-years elapsed since construction. The driver subtracts
    // this from each contract's time-to-expiry, so theta decay is visible.
    virtual double elapsed_years() const = 0;

    virtual std::string name() const = 0;
};

struct SimConfig {
    MarketInputs initial{};
    double real_world_drift = 0.05;   // mu, annualised, for the spot GBM
    double spot_vol = 0.20;           // realised vol of the spot process
    double vol_mean = 0.20;           // implied-vol long-run mean (OU)
    double vol_reversion = 1.5;       // OU mean-reversion speed
    double vol_of_vol = 0.6;          // OU diffusion (annualised)
    double clock_accel = 1.0 / 252.0; // simulated trading-years per real second
    std::uint64_t seed = 0x00A5A5A5C0FFEEULL;
};

// Spot follows geometric Brownian motion; implied vol follows a clamped
// Ornstein-Uhlenbeck process reverting to a mean. Rate and dividend are held
// constant. Fully deterministic given the seed.
class SimulatedFeed : public MarketFeed {
public:
    explicit SimulatedFeed(SimConfig cfg = {});

    MarketInputs advance(double dt_real_seconds) override;
    MarketInputs current() const override { return state_; }
    double elapsed_years() const override { return elapsed_; }
    std::string name() const override { return "Simulated (GBM spot + OU vol)"; }

private:
    SimConfig cfg_;
    MarketInputs state_;
    double elapsed_ = 0.0;
    std::mt19937_64 gen_;
    std::normal_distribution<double> norm_{0.0, 1.0};
};

// Adapter seam for a real data source. Supply a callback returning the latest
// quote (a REST poll, a websocket cache read, a file tail, ...); the engine
// stays agnostic to transport. Time decay here is real wall-clock time.
class CallbackFeed : public MarketFeed {
public:
    using Source = std::function<MarketInputs()>;

    explicit CallbackFeed(Source src, std::string label = "Live (callback)");

    MarketInputs advance(double dt_real_seconds) override;
    MarketInputs current() const override { return state_; }
    double elapsed_years() const override { return elapsed_; }
    std::string name() const override { return label_; }

private:
    Source src_;
    std::string label_;
    MarketInputs state_{};
    double elapsed_ = 0.0;
};

}  // namespace og::feed
