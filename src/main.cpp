// Real-time option-pricing TUI.
//
// Builds a fixed-strike option chain and reprices it continuously as a market
// feed evolves (spot diffuses, implied vol mean-reverts, time-to-expiry
// decays). Two run modes:
//   * live   (default): full-screen, keyboard-driven, redraws in place.
//   * --snapshot / --frames N: plain text to stdout, no screen control. Useful
//     for piping, CI, or any non-interactive console.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "og/feed.hpp"
#include "og/implied_vol.hpp"
#include "og/pricer.hpp"
#include "og/terminal.hpp"
#include "og/types.hpp"

namespace {

volatile std::sig_atomic_t g_stop = 0;
void on_sigint(int) { g_stop = 1; }

struct Palette {
    const char* reset = "";
    const char* bold = "";
    const char* dim = "";
    const char* cyan = "";
    const char* yellow = "";
    const char* green = "";
    const char* red = "";
    const char* gray = "";
    const char* atm = "";
};

Palette make_palette(bool color) {
    if (!color) return Palette{};
    Palette p;
    p.reset = "\x1b[0m";
    p.bold = "\x1b[1m";
    p.dim = "\x1b[2m";
    p.cyan = "\x1b[36m";
    p.yellow = "\x1b[33m";
    p.green = "\x1b[32m";
    p.red = "\x1b[31m";
    p.gray = "\x1b[90m";
    p.atm = "\x1b[48;5;236m";  // dark grey row highlight
    return p;
}

struct Options {
    double spot = 100.0;
    double rate = 0.05;
    double dividend = 0.01;
    double vol = 0.22;
    double expiry = 0.25;          // 3 months
    double strike_step = 5.0;
    int num_strikes = 9;           // odd -> centred
    og::ExerciseStyle style = og::ExerciseStyle::European;
    og::Method method = og::Method::Auto;
    int binomial_steps = og::binomial::kDefaultSteps;
    long mc_paths = 60000;
    std::uint64_t seed = 0x00A5A5A5C0FFEEULL;
    double fps = 12.0;
    bool snapshot = false;         // single frame, plain text
    int frames = 0;                // >0: render N frames (plain) then exit
    bool color = true;
};

void print_help() {
    std::puts(
        "option_greeks - real-time option pricing engine\n"
        "\n"
        "Usage: option_greeks [options]\n"
        "\n"
        "Market:\n"
        "  --spot V        underlying spot (default 100)\n"
        "  --rate V        risk-free rate, decimal (default 0.05)\n"
        "  --div  V        dividend yield, decimal (default 0.01)\n"
        "  --vol  V        initial implied vol, decimal (default 0.22)\n"
        "  --expiry V      time to expiry in years (default 0.25)\n"
        "Chain:\n"
        "  --strikes N     number of strikes, odd (default 9)\n"
        "  --step V        strike spacing (default 5)\n"
        "  --style S       euro|american (default euro)\n"
        "  --method M      auto|bs|binomial|mc (default auto)\n"
        "  --steps N       binomial steps (default 800)\n"
        "  --paths N       monte carlo paths (default 60000)\n"
        "  --seed N        feed/MC RNG seed\n"
        "Run mode:\n"
        "  --fps F         live refresh rate (default 12)\n"
        "  --snapshot      print one frame (plain text) and exit\n"
        "  --frames N      print N frames (plain text) and exit\n"
        "  --no-color      disable ANSI colour\n"
        "  -h, --help      this help\n"
        "\n"
        "Live keys: [q]uit  [space] pause  [a] euro/american  [m] method  [+/-] vol");
}

bool parse_args(int argc, char** argv, Options& o) {
    auto need = [&](int& i) -> const char* {
        if (i + 1 >= argc) {
            std::fprintf(stderr, "missing value for %s\n", argv[i]);
            return nullptr;
        }
        return argv[++i];
    };
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        const char* v = nullptr;
        if (a == "-h" || a == "--help") { print_help(); std::exit(0); }
        else if (a == "--snapshot") { o.snapshot = true; o.color = false; }
        else if (a == "--no-color") { o.color = false; }
        else if (a == "--frames") { if (!(v = need(i))) return false; o.frames = std::atoi(v); o.color = false; }
        else if (a == "--spot") { if (!(v = need(i))) return false; o.spot = std::atof(v); }
        else if (a == "--rate") { if (!(v = need(i))) return false; o.rate = std::atof(v); }
        else if (a == "--div") { if (!(v = need(i))) return false; o.dividend = std::atof(v); }
        else if (a == "--vol") { if (!(v = need(i))) return false; o.vol = std::atof(v); }
        else if (a == "--expiry") { if (!(v = need(i))) return false; o.expiry = std::atof(v); }
        else if (a == "--strikes") { if (!(v = need(i))) return false; o.num_strikes = std::atoi(v); }
        else if (a == "--step") { if (!(v = need(i))) return false; o.strike_step = std::atof(v); }
        else if (a == "--steps") { if (!(v = need(i))) return false; o.binomial_steps = std::atoi(v); }
        else if (a == "--paths") { if (!(v = need(i))) return false; o.mc_paths = std::atol(v); }
        else if (a == "--seed") { if (!(v = need(i))) return false; o.seed = std::strtoull(v, nullptr, 10); }
        else if (a == "--fps") { if (!(v = need(i))) return false; o.fps = std::atof(v); }
        else if (a == "--style") {
            if (!(v = need(i))) return false;
            o.style = (std::strcmp(v, "american") == 0) ? og::ExerciseStyle::American
                                                        : og::ExerciseStyle::European;
        } else if (a == "--method") {
            if (!(v = need(i))) return false;
            if (std::strcmp(v, "bs") == 0) o.method = og::Method::BlackScholes;
            else if (std::strcmp(v, "binomial") == 0) o.method = og::Method::Binomial;
            else if (std::strcmp(v, "mc") == 0) o.method = og::Method::MonteCarlo;
            else o.method = og::Method::Auto;
        } else {
            std::fprintf(stderr, "unknown option: %s (try --help)\n", a.c_str());
            return false;
        }
    }
    if (o.num_strikes < 1) o.num_strikes = 1;
    return true;
}

std::vector<double> build_strikes(const Options& o) {
    // Fixed listed strikes centred on a round number near the initial spot.
    double centre = std::round(o.spot / o.strike_step) * o.strike_step;
    int half = o.num_strikes / 2;
    std::vector<double> ks;
    ks.reserve(o.num_strikes);
    for (int i = -half; i <= half && (int)ks.size() < o.num_strikes; ++i)
        ks.push_back(centre + i * o.strike_step);
    return ks;
}

std::string build_frame(const Options& o, const og::Engine& engine,
                        const og::MarketInputs& mkt, double expiry,
                        og::ExerciseStyle style, og::Method method,
                        const std::vector<double>& strikes, const Palette& pal,
                        double elapsed_real, bool paused, bool screen_control) {
    std::string s;
    s.reserve(4096);
    auto line = [&](const std::string& text) {
        s += text;
        if (screen_control) s += "\x1b[K";  // clear to end of line
        s += "\r\n";
    };

    og::Method eff = method;
    if (eff == og::Method::Auto)
        eff = (style == og::ExerciseStyle::European) ? og::Method::BlackScholes
                                                     : og::Method::Binomial;

    // Header.
    line(std::string(pal.bold) + pal.cyan +
         "  OPTION GREEKS  -  real-time pricing engine" + pal.reset + pal.gray +
         "        feed: Simulated (GBM spot + OU vol)" + pal.reset);
    char info[256];
    std::snprintf(info, sizeof info,
                  "  spot %s%8.2f%s   r %5.2f%%   q %5.2f%%   vol %s%5.1f%%%s   "
                  "T %6.4fy (%4.0fd)   %s%s%s / %s%s   t+%5.1fs%s",
                  pal.yellow, mkt.spot, pal.reset, mkt.rate * 100.0, mkt.dividend * 100.0,
                  pal.yellow, mkt.volatility * 100.0, pal.reset, expiry, expiry * 365.0,
                  pal.bold, og::to_string(style), pal.reset, og::to_string(eff),
                  (paused ? "  [PAUSED]" : ""), elapsed_real, "");
    line(info);
    line("");

    // Column header.
    line(std::string(pal.dim) +
         "  Strike |   Call      D      G       v%    T/day |    Put       D      G       v%    T/day |    IV" +
         pal.reset);
    line(std::string(pal.gray) +
         "  -------+------------------------------------------+--------------------------------------------+--------" +
         pal.reset);

    // Find the at-the-money strike (closest to spot) for highlighting.
    int atm_idx = 0;
    double best = 1e18;
    for (size_t i = 0; i < strikes.size(); ++i) {
        double d = std::fabs(strikes[i] - mkt.spot);
        if (d < best) { best = d; atm_idx = (int)i; }
    }

    og::OptionContract call{}, put{};
    call.expiry = put.expiry = expiry;
    call.style = put.style = style;
    call.type = og::OptionType::Call;
    put.type = og::OptionType::Put;

    for (size_t i = 0; i < strikes.size(); ++i) {
        call.strike = put.strike = strikes[i];
        og::PriceResult c = engine.price(call, mkt, method);
        og::PriceResult p = engine.price(put, mkt, method);
        double iv = og::iv::implied_vol(c.price, call, mkt);  // round-trips to mkt vol (European)

        char row[320];
        std::snprintf(row, sizeof row,
                      "  %7.2f | %8.3f %6.3f %7.4f %6.3f %7.3f | %8.3f %6.3f %7.4f %6.3f %7.3f | %6.2f%%",
                      strikes[i],
                      c.price, c.greeks.delta, c.greeks.gamma, c.greeks.vega / 100.0,
                      c.greeks.theta / 365.0,
                      p.price, p.greeks.delta, p.greeks.gamma, p.greeks.vega / 100.0,
                      p.greeks.theta / 365.0,
                      std::isnan(iv) ? 0.0 : iv * 100.0);
        if ((int)i == atm_idx)
            line(std::string(pal.atm) + pal.bold + row + pal.reset);
        else
            line(row);
    }

    line(std::string(pal.gray) +
         "  -------+------------------------------------------+--------------------------------------------+--------" +
         pal.reset);

    // ATM detail line: full Greek set + a put-call-parity residual as a live
    // correctness check.
    call.strike = put.strike = strikes[atm_idx];
    og::PriceResult c = engine.price(call, mkt, method);
    og::PriceResult p = engine.price(put, mkt, method);
    double df_r = std::exp(-mkt.rate * expiry);
    double df_q = std::exp(-mkt.dividend * expiry);
    double parity_resid = (c.price - p.price) - (mkt.spot * df_q - call.strike * df_r);
    char detail[320];
    std::snprintf(detail, sizeof detail,
                  "  ATM K=%.2f call  rho %6.3f  vanna %7.4f  volga %7.3f   |  put-call parity residual %s%+.2e%s",
                  call.strike, c.greeks.rho / 100.0, c.greeks.vanna, c.greeks.volga,
                  (std::fabs(parity_resid) < 1e-6 ? pal.green : pal.red), parity_resid, pal.reset);
    line(detail);
    if (eff == og::Method::MonteCarlo) {
        char se[160];
        std::snprintf(se, sizeof se,
                      "  monte carlo: %ld paths, antithetic+control-variate, ATM call std err %s%.4f%s",
                      o.mc_paths, pal.yellow, c.std_error, pal.reset);
        line(se);
    }
    line("");
    line(std::string(pal.gray) +
         (screen_control
              ? "  [q]uit   [space] pause   [a] euro/american   [m] method   [+/-] vol"
              : "  (static snapshot)") +
         pal.reset);

    if (screen_control) s += "\x1b[J";  // clear to end of screen
    return s;
}

int run_static(const Options& o, og::Engine& engine, int frames) {
    og::feed::SimConfig fc;
    fc.initial = {o.spot, o.rate, o.dividend, o.vol};
    fc.vol_mean = o.vol;
    fc.spot_vol = o.vol;
    fc.seed = o.seed;
    og::feed::SimulatedFeed feed(fc);
    Palette pal = make_palette(o.color);

    for (int f = 0; f < frames; ++f) {
        og::MarketInputs mkt = (f == 0) ? feed.current() : feed.advance(1.0);
        double expiry = std::max(o.expiry - feed.elapsed_years(), 1.0 / (365.0 * 24.0));
        auto t0 = std::chrono::steady_clock::now();
        std::string frame =
            build_frame(o, engine, mkt, expiry, o.style, o.method, build_strikes(o), pal,
                        feed.elapsed_years() * 252.0, false, false);
        double ms = std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - t0).count();
        // Re-render the footer compute time now that we have measured it.
        std::printf("%s  (frame %d, recompute %.2f ms)\n\n", frame.c_str(), f + 1, ms);
    }
    return 0;
}

int run_live(const Options& o, og::Engine& engine) {
    if (!og::term::enable_ansi()) {
        std::fprintf(stderr,
                     "ANSI terminal not available (output redirected?). "
                     "Use --snapshot for plain text.\n");
        return run_static(o, engine, 1);
    }
    std::signal(SIGINT, on_sigint);

    og::feed::SimConfig fc;
    fc.initial = {o.spot, o.rate, o.dividend, o.vol};
    fc.vol_mean = o.vol;
    fc.spot_vol = o.vol;
    fc.seed = o.seed;
    og::feed::SimulatedFeed feed(fc);
    Palette pal = make_palette(o.color);

    og::ExerciseStyle style = o.style;
    og::Method method = o.method;
    bool paused = false;
    double vol_nudge = 0.0;

    og::term::hide_cursor();
    og::term::clear_screen();

    const double frame_dt = 1.0 / std::max(o.fps, 1.0);
    auto last = std::chrono::steady_clock::now();
    double elapsed_real = 0.0;

    while (!g_stop) {
        auto now = std::chrono::steady_clock::now();
        double dt = std::chrono::duration<double>(now - last).count();
        last = now;
        elapsed_real += dt;

        og::MarketInputs mkt = paused ? feed.current() : feed.advance(dt);
        mkt.volatility = std::clamp(mkt.volatility + vol_nudge, 0.01, 3.0);
        double expiry = std::max(o.expiry - feed.elapsed_years(), 1.0 / (365.0 * 24.0));

        auto c0 = std::chrono::steady_clock::now();
        std::string frame = build_frame(o, engine, mkt, expiry, style, method,
                                        build_strikes(o), pal, elapsed_real, paused, true);
        double ms = std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - c0).count();
        // Patch the measured compute time into the already-built frame by
        // simply appending; simpler: rebuild not needed, so just print and add.
        og::term::move_home();
        std::fputs(frame.c_str(), stdout);
        std::printf("\r  compute %.2f ms/frame\x1b[K", ms);
        std::fflush(stdout);

        // Drain keyboard.
        while (og::term::key_available()) {
            int k = og::term::read_key();
            if (k == 0 || k == 224) { og::term::read_key(); continue; }  // ignore arrows
            if (k == 'q' || k == 'Q' || k == 27) { g_stop = 1; }
            else if (k == ' ') paused = !paused;
            else if (k == 'a' || k == 'A')
                style = (style == og::ExerciseStyle::European) ? og::ExerciseStyle::American
                                                               : og::ExerciseStyle::European;
            else if (k == 'm' || k == 'M') {
                method = static_cast<og::Method>((static_cast<int>(method) + 1) % 4);
            } else if (k == '+' || k == '=') vol_nudge += 0.01;
            else if (k == '-' || k == '_') vol_nudge -= 0.01;
        }

        std::this_thread::sleep_for(std::chrono::duration<double>(frame_dt));
    }

    og::term::show_cursor();
    std::fputs("\x1b[0m\n", stdout);
    std::fflush(stdout);
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    Options o;
    if (!parse_args(argc, argv, o)) return 2;

    og::EngineConfig ec;
    ec.binomial_steps = o.binomial_steps;
    ec.mc.num_paths = o.mc_paths;
    ec.mc.seed = o.seed;
    og::Engine engine(ec);

    if (o.snapshot) return run_static(o, engine, 1);
    if (o.frames > 0) return run_static(o, engine, o.frames);
    return run_live(o, engine);
}
