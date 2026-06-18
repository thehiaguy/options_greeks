// Unified pricing façade. Dispatches a contract to the appropriate model and
// returns a price with Greeks (and, for Monte Carlo, a standard error).
#pragma once

#include "og/binomial.hpp"
#include "og/monte_carlo.hpp"
#include "og/types.hpp"

namespace og {

struct EngineConfig {
    int binomial_steps = binomial::kDefaultSteps;
    mc::Config mc{};
};

class Engine {
public:
    explicit Engine(EngineConfig cfg = {}) : cfg_(cfg) {}

    // Price + Greeks. `Method::Auto` selects the natural model: closed-form
    // Black-Scholes for European exercise, the CRR lattice for American.
    //
    // Notes on explicit overrides:
    //   * Black-Scholes on an American contract prices it as European.
    //   * Monte Carlo prices the European payoff (no early exercise); on an
    //     American contract this is a lower bound, so Auto never picks it there.
    PriceResult price(const OptionContract& c, const MarketInputs& m,
                      Method method = Method::Auto) const;

    const EngineConfig& config() const { return cfg_; }
    EngineConfig& config() { return cfg_; }

private:
    EngineConfig cfg_;
};

}  // namespace og
