// Generalised Black-Scholes-Merton closed form for European options with a
// continuous dividend yield q.
#pragma once

#include "og/types.hpp"

namespace og::bs {

// European option price. Handles the degenerate limits exactly:
//   * T <= 0 or sigma <= 0  -> deterministic, returns discounted intrinsic.
double price(const OptionContract& c, const MarketInputs& m);

// Price together with all analytic Greeks (delta, gamma, vega, theta, rho,
// vanna, volga). One evaluation of d1/d2 feeds every sensitivity, so this is
// both faster and more consistent than bumping.
PriceResult price_greeks(const OptionContract& c, const MarketInputs& m);

}  // namespace og::bs
