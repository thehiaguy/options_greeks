#include <cmath>

#include "og/black_scholes.hpp"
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

TEST_CASE("Black-Scholes known ATM value") {
    // S=K=100, r=q=0, vol=20%, T=1 -> closed form 100*(2N(0.1)-1) = 7.96556745.
    auto m = market(100, 0.0, 0.0, 0.20);
    CHECK_CLOSE(bs::price(opt(100, 1.0, OptionType::Call), m), 7.96556745540581, 1e-6);
    // With r=q=0, parity forces put == call.
    CHECK_CLOSE(bs::price(opt(100, 1.0, OptionType::Put), m), 7.96556745540581, 1e-6);
}

TEST_CASE("Black-Scholes reference value with rates") {
    // Hull textbook benchmark: S=42,K=40,r=10%,q=0,vol=20%,T=0.5 -> call ~4.76.
    auto m = market(42, 0.10, 0.0, 0.20);
    double call = bs::price(opt(40, 0.5, OptionType::Call), m);
    double put = bs::price(opt(40, 0.5, OptionType::Put), m);
    CHECK_CLOSE(call, 4.7594, 1e-3);
    // Internal consistency via put-call parity (q = 0).
    double rhs = 42.0 - 40.0 * std::exp(-0.10 * 0.5);
    CHECK_CLOSE(call - put, rhs, 1e-10);
}

TEST_CASE("Put-call parity holds across moneyness") {
    auto m = market(100, 0.04, 0.02, 0.25);
    for (double K : {70.0, 90.0, 100.0, 110.0, 130.0}) {
        double c = bs::price(opt(K, 0.75, OptionType::Call), m);
        double p = bs::price(opt(K, 0.75, OptionType::Put), m);
        double rhs = m.spot * std::exp(-m.dividend * 0.75) - K * std::exp(-m.rate * 0.75);
        CHECK_CLOSE(c - p, rhs, 1e-10);
    }
}

TEST_CASE("Analytic Greeks match central finite differences") {
    auto m = market(100, 0.05, 0.015, 0.22);
    for (OptionType t : {OptionType::Call, OptionType::Put}) {
        auto c = opt(105, 0.6, t);
        PriceResult g = bs::price_greeks(c, m);

        auto price_with = [&](MarketInputs mm) { return bs::price(c, mm); };

        double hs = 1e-4 * m.spot;
        MarketInputs su = m, sd = m; su.spot += hs; sd.spot -= hs;
        double fd_delta = (price_with(su) - price_with(sd)) / (2 * hs);
        double fd_gamma = (price_with(su) - 2 * price_with(m) + price_with(sd)) / (hs * hs);
        CHECK_CLOSE(g.greeks.delta, fd_delta, 1e-5);
        CHECK_CLOSE(g.greeks.gamma, fd_gamma, 1e-4);

        double hv = 1e-5;
        MarketInputs vu = m, vd = m; vu.volatility += hv; vd.volatility -= hv;
        CHECK_CLOSE(g.greeks.vega, (price_with(vu) - price_with(vd)) / (2 * hv), 1e-3);

        double hr = 1e-6;
        MarketInputs ru = m, rd = m; ru.rate += hr; rd.rate -= hr;
        CHECK_CLOSE(g.greeks.rho, (price_with(ru) - price_with(rd)) / (2 * hr), 1e-3);

        // theta = -dV/dT (calendar decay).
        double ht = 1e-5;
        OptionContract cu = c, cd = c; cu.expiry += ht; cd.expiry -= ht;
        double fd_theta = -(bs::price(cu, m) - bs::price(cd, m)) / (2 * ht);
        CHECK_CLOSE(g.greeks.theta, fd_theta, 1e-3);
    }
}

TEST_CASE("Vanna and volga match cross finite differences") {
    auto m = market(100, 0.03, 0.0, 0.30);
    auto c = opt(95, 1.0, OptionType::Call);
    PriceResult g = bs::price_greeks(c, m);

    // vanna = dVega/dSpot.
    double hs = 1e-3 * m.spot;
    MarketInputs su = m, sd = m; su.spot += hs; sd.spot -= hs;
    double vanna_fd = (bs::price_greeks(c, su).greeks.vega - bs::price_greeks(c, sd).greeks.vega) / (2 * hs);
    CHECK_CLOSE(g.greeks.vanna, vanna_fd, 1e-3);

    // volga = dVega/dVol.
    double hv = 1e-4;
    MarketInputs vu = m, vd = m; vu.volatility += hv; vd.volatility -= hv;
    double volga_fd = (bs::price_greeks(c, vu).greeks.vega - bs::price_greeks(c, vd).greeks.vega) / (2 * hv);
    CHECK_CLOSE(g.greeks.volga, volga_fd, 1e-2);
}

TEST_CASE("Degenerate limits are handled, not NaN") {
    auto m = market(100, 0.05, 0.0, 0.20);

    // At expiry: price is intrinsic.
    CHECK_CLOSE(bs::price(opt(90, 0.0, OptionType::Call), m), 10.0, 1e-12);
    CHECK_CLOSE(bs::price(opt(110, 0.0, OptionType::Call), m), 0.0, 1e-12);

    // Zero vol: discounted intrinsic of the forward.
    auto zero_vol = market(100, 0.05, 0.0, 0.0);
    double fwd = 100 * std::exp(0.05 * 1.0);
    double expected = std::exp(-0.05 * 1.0) * std::max(fwd - 95.0, 0.0);
    CHECK_CLOSE(bs::price(opt(95, 1.0, OptionType::Call), zero_vol), expected, 1e-9);

    // Deep OTM short maturity: finite, non-negative, no NaN.
    double deep = bs::price(opt(300, 0.01, OptionType::Call), m);
    CHECK(std::isfinite(deep));
    CHECK(deep >= 0.0);
    PriceResult g = bs::price_greeks(opt(300, 0.01, OptionType::Call), m);
    CHECK(std::isfinite(g.greeks.delta));
    CHECK(std::isfinite(g.greeks.gamma));
}
