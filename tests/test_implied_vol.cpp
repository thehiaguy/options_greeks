#include <cmath>

#include "og/black_scholes.hpp"
#include "og/implied_vol.hpp"
#include "test_framework.hpp"

using namespace og;

namespace {
MarketInputs market(double S, double r, double q, double vol) {
    return MarketInputs{S, r, q, vol};
}
OptionContract opt(double K, double T, OptionType t) {
    OptionContract c;
    c.strike = K;
    c.expiry = T;
    c.type = t;
    c.style = ExerciseStyle::European;
    return c;
}
}  // namespace

TEST_CASE("Implied vol round-trips across a stress grid") {
    // Wide net over vol, moneyness and maturity, including the short-dated,
    // deep-OTM corners where naive Newton diverges.
    int well_posed = 0;
    for (double vol : {0.05, 0.10, 0.20, 0.50, 1.00}) {
        for (double K : {60.0, 80.0, 100.0, 120.0, 150.0}) {
            for (double T : {0.02, 0.25, 1.0, 3.0}) {
                for (OptionType t : {OptionType::Call, OptionType::Put}) {
                    auto m = market(100, 0.04, 0.01, vol);
                    auto c = opt(K, T, t);
                    double px = bs::price(c, m);
                    double iv = og::iv::implied_vol(px, c, m);
                    double vega = bs::price_greeks(c, m).greeks.vega;

                    if (vega < 1e-4) {
                        // Ill-conditioned: vol is barely identifiable. Only
                        // require that, if a value is returned, it reprices.
                        if (std::isfinite(iv)) {
                            auto mm = m;
                            mm.volatility = iv;
                            CHECK_CLOSE(bs::price(c, mm), px, 1e-6);
                        }
                    } else {
                        ++well_posed;
                        CHECK(std::isfinite(iv));
                        CHECK_CLOSE(iv, vol, 1e-5);
                    }
                }
            }
        }
    }
    CHECK(well_posed > 100);  // the grid really did exercise the solver
}

TEST_CASE("Implied vol rejects prices outside no-arbitrage bounds") {
    auto m = market(100, 0.05, 0.0, 0.20);
    auto call = opt(100, 1.0, OptionType::Call);

    // Above the upper bound (asset price): no solution.
    CHECK(std::isnan(og::iv::implied_vol(m.spot + 1.0, call, m)));
    // Below the intrinsic floor: no solution.
    double floor = std::max(m.spot * std::exp(-m.dividend) - call.strike * std::exp(-m.rate), 0.0);
    CHECK(std::isnan(og::iv::implied_vol(floor - 0.5, call, m)));
}

TEST_CASE("Implied vol converges on a near-expiry deep-OTM quote") {
    // The classic case that breaks unguarded Newton: tiny time value, small
    // vega. The safeguarded solver still recovers the vol.
    auto m = market(100, 0.01, 0.0, 0.35);
    auto c = opt(130, 0.05, OptionType::Call);
    double px = bs::price(c, m);
    og::iv::Result r = og::iv::solve(px, c, m);
    CHECK(r.converged);
    CHECK_CLOSE(r.vol, 0.35, 1e-4);
}

TEST_CASE("Solver reports iteration count and converges quickly when well-posed") {
    auto m = market(100, 0.03, 0.0, 0.25);
    auto c = opt(100, 0.5, OptionType::Call);
    double px = bs::price(c, m);
    og::iv::Result r = og::iv::solve(px, c, m);
    CHECK(r.converged);
    CHECK(r.iterations <= 12);  // safeguarded Newton is fast near ATM
}
