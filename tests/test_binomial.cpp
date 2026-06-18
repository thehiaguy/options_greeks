#include <cmath>

#include "og/binomial.hpp"
#include "og/black_scholes.hpp"
#include "test_framework.hpp"

using namespace og;

namespace {
MarketInputs market(double S, double r, double q, double vol) {
    return MarketInputs{S, r, q, vol};
}
OptionContract opt(double K, double T, OptionType t, ExerciseStyle s) {
    OptionContract c;
    c.strike = K;
    c.expiry = T;
    c.type = t;
    c.style = s;
    return c;
}
}  // namespace

TEST_CASE("European binomial converges to Black-Scholes") {
    auto m = market(100, 0.05, 0.0, 0.2);
    for (double K : {80.0, 100.0, 120.0}) {
        for (OptionType t : {OptionType::Call, OptionType::Put}) {
            auto c = opt(K, 1.0, t, ExerciseStyle::European);
            double bsp = bs::price(c, m);
            double bin = binomial::price(c, m, 2000);
            CHECK_CLOSE(bin, bsp, 3e-2);
        }
    }
}

TEST_CASE("American call without dividends equals European") {
    // With q = 0 it is never optimal to exercise a call early, so the
    // early-exercise test never fires and the two prices coincide exactly.
    auto m = market(100, 0.05, 0.0, 0.25);
    auto eu = opt(100, 1.0, OptionType::Call, ExerciseStyle::European);
    auto am = opt(100, 1.0, OptionType::Call, ExerciseStyle::American);
    double pe = binomial::price(eu, m, 1000);
    double pa = binomial::price(am, m, 1000);
    CHECK_CLOSE(pe, pa, 1e-9);
    CHECK_CLOSE(pa, bs::price(eu, m), 3e-2);
}

TEST_CASE("American put carries an early-exercise premium") {
    auto m = market(100, 0.08, 0.0, 0.30);
    auto eu = opt(100, 1.0, OptionType::Put, ExerciseStyle::European);
    auto am = opt(100, 1.0, OptionType::Put, ExerciseStyle::American);
    double pe = binomial::price(eu, m, 1500);
    double pa = binomial::price(am, m, 1500);
    CHECK(pa > pe);                          // premium is strictly positive
    CHECK(pa >= intrinsic(am, m.spot));      // never worth less than exercising
    CHECK_CLOSE(pe, bs::price(eu, m), 3e-2); // European leg still matches BS
}

TEST_CASE("Deep in-the-money American put is exercised immediately") {
    // S well below K with positive rates: continuation < intrinsic, so the
    // American put equals its intrinsic value.
    auto m = market(50, 0.10, 0.0, 0.20);
    auto am = opt(100, 1.0, OptionType::Put, ExerciseStyle::American);
    double pa = binomial::price(am, m, 1000);
    CHECK_CLOSE(pa, 50.0, 1e-6);
}

TEST_CASE("Binomial Greeks approximate Black-Scholes Greeks") {
    auto m = market(100, 0.05, 0.01, 0.22);
    auto c = opt(105, 0.6, OptionType::Call, ExerciseStyle::European);
    PriceResult bg = binomial::price_greeks(c, m, 1500);
    PriceResult ag = bs::price_greeks(c, m);
    CHECK_CLOSE(bg.greeks.delta, ag.greeks.delta, 2e-2);
    CHECK_CLOSE(bg.greeks.gamma, ag.greeks.gamma, 2e-2);
    CHECK_CLOSE(bg.greeks.vega, ag.greeks.vega, 0.6);
    CHECK_CLOSE(bg.greeks.theta, ag.greeks.theta, 0.8);
    CHECK_CLOSE(bg.greeks.rho, ag.greeks.rho, 0.6);
}
