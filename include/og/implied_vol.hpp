// Implied-volatility inversion of the European Black-Scholes price.
//
// Inverting price -> vol is where naive root-finding falls apart: vega vanishes
// for deep in/out-of-the-money or near-expiry quotes, so an unguarded Newton
// step can overshoot to a negative or absurd vol and diverge. The solver here
// is a safeguarded Newton iteration (a la Numerical Recipes' rtsafe): it always
// holds a sign-changing bracket and reverts to bisection whenever a Newton step
// would escape the bracket or vega is too small to trust. Given a price inside
// the no-arbitrage bounds it is guaranteed to converge.
#pragma once

#include "og/types.hpp"

namespace og::iv {

struct Result {
    double vol = 0.0;
    bool converged = false;
    int iterations = 0;
};

// Solve for the volatility that reproduces `market_price` under European
// Black-Scholes. `m.volatility` is ignored (it is the unknown). American-style
// contracts are inverted against the European model, the market convention for
// quoted implied vol.
Result solve(double market_price, const OptionContract& c, const MarketInputs& m,
             double tol = 1e-8, int max_iter = 100);

// Convenience wrapper: returns the implied vol, or NaN if the price is outside
// the no-arbitrage bounds (no solution exists).
double implied_vol(double market_price, const OptionContract& c, const MarketInputs& m);

}  // namespace og::iv
