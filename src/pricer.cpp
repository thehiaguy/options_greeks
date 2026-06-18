#include "og/pricer.hpp"

#include "og/black_scholes.hpp"

namespace og {

PriceResult Engine::price(const OptionContract& c, const MarketInputs& m, Method method) const {
    if (method == Method::Auto) {
        method = (c.style == ExerciseStyle::European) ? Method::BlackScholes : Method::Binomial;
    }

    switch (method) {
        case Method::BlackScholes:
            return bs::price_greeks(c, m);
        case Method::Binomial:
            return binomial::price_greeks(c, m, cfg_.binomial_steps);
        case Method::MonteCarlo: {
            mc::Pricer pricer(cfg_.mc);
            return pricer.price_greeks(c, m);
        }
        case Method::Auto:
            break;  // resolved above
    }
    // Unreachable, but keep a defined fallback.
    return bs::price_greeks(c, m);
}

}  // namespace og
