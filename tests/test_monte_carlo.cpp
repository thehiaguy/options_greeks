#include <cmath>

#include "og/black_scholes.hpp"
#include "og/monte_carlo.hpp"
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

TEST_CASE("Monte Carlo agrees with Black-Scholes within sampling error") {
    auto m = market(100, 0.05, 0.0, 0.20);
    mc::Config cfg;
    cfg.num_paths = 200000;
    cfg.seed = 0xBEEF;
    mc::Pricer pricer(cfg);

    for (double K : {80.0, 100.0, 120.0}) {
        for (OptionType t : {OptionType::Call, OptionType::Put}) {
            auto c = opt(K, 1.0, t);
            PriceResult r = pricer.price(c, m);
            double ref = bs::price(c, m);
            CHECK(r.std_error > 0.0);
            // Within 5 sigma and a small absolute floor.
            CHECK_CLOSE(r.price, ref, std::max(5.0 * r.std_error, 0.02));
        }
    }
}

TEST_CASE("Control variate and antithetics reduce variance") {
    auto m = market(100, 0.05, 0.0, 0.25);
    auto c = opt(100, 1.0, OptionType::Call);

    mc::Config plain;
    plain.num_paths = 50000;
    plain.seed = 7;
    plain.antithetic = false;
    plain.control_variate = false;

    mc::Config cv = plain;
    cv.control_variate = true;

    mc::Config full = plain;
    full.antithetic = true;
    full.control_variate = true;

    double se_plain = mc::Pricer(plain).price(c, m).std_error;
    double se_cv = mc::Pricer(cv).price(c, m).std_error;
    double se_full = mc::Pricer(full).price(c, m).std_error;

    CHECK(se_cv < se_plain);     // control variate helps
    CHECK(se_full < se_cv);      // antithetic on top helps further
}

TEST_CASE("Monte Carlo Greeks approximate analytic Greeks") {
    auto m = market(100, 0.05, 0.0, 0.20);
    auto c = opt(100, 1.0, OptionType::Call);
    mc::Config cfg;
    cfg.num_paths = 200000;
    cfg.seed = 0x1234;
    PriceResult r = mc::Pricer(cfg).price_greeks(c, m);
    PriceResult a = bs::price_greeks(c, m);
    CHECK_CLOSE(r.greeks.delta, a.greeks.delta, 2e-2);
    CHECK_CLOSE(r.greeks.vega, a.greeks.vega, 2.5);
}

TEST_CASE("Monte Carlo standard error shrinks like 1/sqrt(N)") {
    auto m = market(100, 0.05, 0.0, 0.20);
    auto c = opt(100, 1.0, OptionType::Call);
    mc::Config small;
    small.num_paths = 20000;
    small.seed = 3;
    small.control_variate = false;
    small.antithetic = false;
    mc::Config big = small;
    big.num_paths = 80000;  // 4x paths -> ~2x smaller error

    double se_small = mc::Pricer(small).price(c, m).std_error;
    double se_big = mc::Pricer(big).price(c, m).std_error;
    CHECK_CLOSE(se_small / se_big, 2.0, 0.3);
}
