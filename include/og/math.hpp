// Numerically careful standard-normal helpers.
//
// These are the foundation of every closed-form result in the engine, so the
// implementations prioritise accuracy in the tails over micro-optimisation.
#pragma once

namespace og::math {

// 1 / sqrt(2) and 1 / sqrt(2*pi), to full double precision.
inline constexpr double kInvSqrt2   = 0.70710678118654752440;
inline constexpr double kInvSqrt2Pi = 0.39894228040143267794;

// Standard normal probability density function.
double norm_pdf(double x);

// Standard normal cumulative distribution function.
//
// Implemented as 0.5 * erfc(-x / sqrt(2)) rather than 0.5 * (1 + erf(...)).
// In the left tail erf(x) -> -1, so 1 + erf(x) suffers catastrophic
// cancellation; erfc computes the small tail probability directly and stays
// accurate to full precision for very negative x (deep out-of-the-money).
double norm_cdf(double x);

// Inverse standard normal CDF (quantile function), accurate to ~1e-15.
//
// Acklam's rational approximation followed by one Halley refinement step using
// erfc. Used by the Monte Carlo engine for inverse-transform sampling, which
// makes antithetic pairing exact (Phi^-1(1-u) = -Phi^-1(u)).
double norm_inv_cdf(double p);

}  // namespace og::math
