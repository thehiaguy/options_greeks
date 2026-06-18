// Core value types shared across the pricing engine.
//
// Conventions (important — kept consistent everywhere):
//   * Rates and yields are continuously compounded, expressed as decimals
//     (5% -> 0.05).
//   * Volatility `sigma` is annualised, as a decimal (22% -> 0.22).
//   * Time `expiry` (T) is in years.
//   * Greek storage units (raw, unscaled):
//       delta  : dV/dS                 (per 1.00 of spot)
//       gamma  : d2V/dS2
//       vega   : dV/dsigma             (per 1.00 = 100 vol points)
//       theta  : dV/dt  (calendar)     (per year; negative for long options)
//       rho    : dV/dr                 (per 1.00 = 100 rate points)
//       vanna  : d2V/dS dsigma
//       volga  : d2V/dsigma2  (a.k.a. vomma)
//     The terminal UI rescales for display (vega per 1%, theta per day, etc.);
//     the engine always stores the raw partial derivatives.
#pragma once

#include <string>

namespace og {

enum class OptionType { Call, Put };
enum class ExerciseStyle { European, American };

// Method used to produce a price. `Auto` picks the natural choice for the
// contract's exercise style (closed form for European, lattice for American).
enum class Method { Auto, BlackScholes, Binomial, MonteCarlo };

// Market state at a point in time. (q is the continuous dividend yield, so the
// generalised Black-Scholes-Merton model covers equities, indices and — with
// q = foreign rate — FX.)
struct MarketInputs {
    double spot = 100.0;        // S
    double rate = 0.05;         // r
    double dividend = 0.0;      // q
    double volatility = 0.20;   // sigma
};

struct OptionContract {
    double strike = 100.0;      // K
    double expiry = 1.0;        // T, in years
    OptionType type = OptionType::Call;
    ExerciseStyle style = ExerciseStyle::European;
};

struct Greeks {
    double delta = 0.0;
    double gamma = 0.0;
    double vega = 0.0;
    double theta = 0.0;
    double rho = 0.0;
    double vanna = 0.0;
    double volga = 0.0;
};

struct PriceResult {
    double price = 0.0;
    Greeks greeks{};
    // Monte Carlo only: sample standard error of the price estimate. Zero for
    // deterministic methods.
    double std_error = 0.0;
    Method method = Method::Auto;
};

inline const char* to_string(OptionType t) {
    return t == OptionType::Call ? "Call" : "Put";
}
inline const char* to_string(ExerciseStyle s) {
    return s == ExerciseStyle::European ? "European" : "American";
}
inline const char* to_string(Method m) {
    switch (m) {
        case Method::BlackScholes: return "Black-Scholes";
        case Method::Binomial:     return "Binomial(CRR)";
        case Method::MonteCarlo:   return "MonteCarlo";
        case Method::Auto:         return "Auto";
    }
    return "?";
}

// Sign multiplier for payoffs/closed forms: +1 for calls, -1 for puts.
inline double phi(OptionType t) { return t == OptionType::Call ? 1.0 : -1.0; }

// Intrinsic (exercise-now) value, undiscounted.
inline double intrinsic(const OptionContract& c, double spot) {
    double d = phi(c.type) * (spot - c.strike);
    return d > 0.0 ? d : 0.0;
}

}  // namespace og
