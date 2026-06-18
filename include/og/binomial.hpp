// Cox-Ross-Rubinstein binomial lattice. Prices both European and American
// exercise; the early-exercise test on each node is what closed-form
// Black-Scholes cannot capture for American puts (and dividend-paying calls).
#pragma once

#include "og/types.hpp"

namespace og::binomial {

inline constexpr int kDefaultSteps = 800;

// Price only. `steps` is the number of time slices in the tree.
double price(const OptionContract& c, const MarketInputs& m, int steps = kDefaultSteps);

// Price plus Greeks. Delta, gamma and theta are extracted from the first nodes
// of the lattice at no extra cost; vega and rho use central finite differences
// (small, symmetric input bumps with the tree rebuilt), which is the standard
// approach since the tree has no analytic vol/rate sensitivity.
PriceResult price_greeks(const OptionContract& c, const MarketInputs& m,
                         int steps = kDefaultSteps);

}  // namespace og::binomial
