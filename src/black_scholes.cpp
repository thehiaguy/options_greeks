#include "og/black_scholes.hpp"

#include <algorithm>
#include <cmath>

#include "og/math.hpp"

namespace og::bs {

namespace {

// Shared intermediate quantities. Computing these once keeps every Greek
// consistent with the price.
struct Coeffs {
    double sqrtT;       // sqrt(T)
    double vol_sqrtT;   // sigma * sqrt(T)
    double df_r;        // exp(-r T)   risk-free discount factor
    double df_q;        // exp(-q T)   dividend discount factor
    double d1;
    double d2;
    double pdf_d1;      // n(d1)
};

Coeffs make_coeffs(const OptionContract& c, const MarketInputs& m) {
    Coeffs k;
    k.sqrtT = std::sqrt(c.expiry);
    k.vol_sqrtT = m.volatility * k.sqrtT;
    k.df_r = std::exp(-m.rate * c.expiry);
    k.df_q = std::exp(-m.dividend * c.expiry);
    // log(S/K) is the numerically sensitive term; std::log handles small
    // arguments fine, and vol_sqrtT > 0 is guaranteed by the caller.
    double log_moneyness = std::log(m.spot / c.strike);
    k.d1 = (log_moneyness + (m.rate - m.dividend + 0.5 * m.volatility * m.volatility) * c.expiry) /
           k.vol_sqrtT;
    k.d2 = k.d1 - k.vol_sqrtT;
    k.pdf_d1 = math::norm_pdf(k.d1);
    return k;
}

// True when the model degenerates to a deterministic forward (no diffusion):
// at/near expiry, zero vol, or a non-positive spot/strike that the diffusion
// formulas cannot represent.
bool is_degenerate(const OptionContract& c, const MarketInputs& m) {
    return c.expiry <= 0.0 || m.volatility <= 0.0 || m.spot <= 0.0 || c.strike <= 0.0;
}

// Deterministic-limit price: discount the payoff of the certain forward value.
// Used when there is no diffusion to integrate over.
double degenerate_price(const OptionContract& c, const MarketInputs& m) {
    double df_r = std::exp(-m.rate * std::max(c.expiry, 0.0));
    double df_q = std::exp(-m.dividend * std::max(c.expiry, 0.0));
    double fwd = m.spot * df_q / df_r;                 // forward price * df_r cancels below
    double payoff = std::max(phi(c.type) * (fwd - c.strike), 0.0);
    return df_r * payoff;
}

}  // namespace

double price(const OptionContract& c, const MarketInputs& m) {
    if (is_degenerate(c, m)) return degenerate_price(c, m);

    Coeffs k = make_coeffs(c, m);
    double s = phi(c.type);
    double nd1 = math::norm_cdf(s * k.d1);
    double nd2 = math::norm_cdf(s * k.d2);
    return s * (m.spot * k.df_q * nd1 - c.strike * k.df_r * nd2);
}

PriceResult price_greeks(const OptionContract& c, const MarketInputs& m) {
    PriceResult out;
    out.method = Method::BlackScholes;

    if (is_degenerate(c, m)) {
        // In the deterministic limit the only meaningful sensitivity is delta,
        // which becomes the (discounted) exercise indicator. Gamma/vega/etc.
        // collapse to zero (or a Dirac spike at the strike, reported as 0).
        out.price = degenerate_price(c, m);
        double df_q = std::exp(-m.dividend * std::max(c.expiry, 0.0));
        bool in_money = phi(c.type) * (m.spot - c.strike) > 0.0;
        out.greeks.delta = in_money ? phi(c.type) * df_q : 0.0;
        return out;
    }

    Coeffs k = make_coeffs(c, m);
    double s = phi(c.type);
    double nd1 = math::norm_cdf(s * k.d1);   // N(d1) for calls, N(-d1) for puts
    double nd2 = math::norm_cdf(s * k.d2);

    out.price = s * (m.spot * k.df_q * nd1 - c.strike * k.df_r * nd2);

    // First-order Greeks.
    out.greeks.delta = s * k.df_q * nd1;
    out.greeks.gamma = k.df_q * k.pdf_d1 / (m.spot * k.vol_sqrtT);
    out.greeks.vega = m.spot * k.df_q * k.pdf_d1 * k.sqrtT;
    out.greeks.rho = s * c.strike * c.expiry * k.df_r * nd2;

    // Theta = dV/dt with calendar time, hence the overall minus sign. The three
    // terms are: time decay of optionality, interest on the strike leg, and the
    // dividend carry on the spot leg.
    double decay = -(m.spot * k.df_q * k.pdf_d1 * m.volatility) / (2.0 * k.sqrtT);
    double rate_term = -s * m.rate * c.strike * k.df_r * nd2;
    double div_term = s * m.dividend * m.spot * k.df_q * nd1;
    out.greeks.theta = decay + rate_term + div_term;

    // Second-order cross Greeks (same for calls and puts).
    out.greeks.vanna = -k.df_q * k.pdf_d1 * k.d2 / m.volatility;
    out.greeks.volga = out.greeks.vega * k.d1 * k.d2 / m.volatility;

    return out;
}

}  // namespace og::bs
