// Monte Carlo pricer for European payoffs under geometric Brownian motion.
//
// The terminal spot has a known lognormal law, so paths are sampled in one shot
// (no time stepping needed for vanilla European options). Two variance-reduction
// techniques are layered on:
//   * Antithetic variates: each draw Z is paired with -Z. Inverse-transform
//     sampling makes the pair exact, since Phi^-1(1-u) = -Phi^-1(u).
//   * Control variate: the discounted terminal spot has known mean S*e^{-qT};
//     regressing it out removes the variance it shares with the payoff.
//
// Greeks use common random numbers: every repricing re-seeds the generator, so
// the same path set is reused and finite differences are not swamped by Monte
// Carlo noise.
#pragma once

#include <cstdint>

#include "og/types.hpp"

namespace og::mc {

struct Config {
    long num_paths = 200000;   // number of estimation units (see antithetic note)
    bool antithetic = true;    // pair each Z with -Z (doubles evaluations/unit)
    bool control_variate = true;
    std::uint64_t seed = 0x9E3779B97F4A7C15ULL;
};

class Pricer {
public:
    explicit Pricer(Config cfg = {}) : cfg_(cfg) {}

    // Price plus sample standard error. Deterministic for a fixed seed.
    PriceResult price(const OptionContract& c, const MarketInputs& m) const;

    // Price plus Greeks via common-random-number central differences.
    PriceResult price_greeks(const OptionContract& c, const MarketInputs& m) const;

    const Config& config() const { return cfg_; }

private:
    Config cfg_;
};

}  // namespace og::mc
