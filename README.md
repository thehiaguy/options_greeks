# option_greeks — a real-time option pricing engine

A C++ engine that prices equity options and their Greeks **continuously, in real
time**, rendered as a live terminal dashboard. It covers the three workhorse
valuation methods — closed-form Black–Scholes, a binomial lattice for American
exercise, and Monte Carlo with variance reduction — and a robust implied-vol
solver, with attention paid throughout to **numerical stability** in the corners
where naive implementations break (deep in/out-of-the-money, near expiry, tiny
vega, fat tails).

```
  OPTION GREEKS  -  real-time pricing engine        feed: Simulated (GBM spot + OU vol)
  spot   101.44   r  5.00%   q  1.00%   vol  22.6%   T 0.2460y (  90d)   European / Black-Scholes   t+  1.0s

  Strike |   Call      D      G       v%    T/day |    Put       D      G       v%    T/day |    IV
  -------+------------------------------------------+--------------------------------------------+--------
    95.00 |    8.986  0.765  0.0268  0.153  -0.027 |    1.631 -0.232  0.0268  0.153  -0.017 |  22.60%
   100.00 |    5.780  0.606  0.0337  0.193  -0.030 |    3.364 -0.392  0.0337  0.193  -0.019 |  22.60%
   105.00 |    3.428  0.434  0.0345  0.198  -0.029 |    5.950 -0.564  0.0345  0.198  -0.018 |  22.60%
  -------+------------------------------------------+--------------------------------------------+--------
  ATM K=100.00 call  rho  0.137  vanna -0.2709  volga   3.703   |  put-call parity residual +1.42e-14
```

The whole chain reprices in well under a millisecond per frame with the analytic
and lattice models, so the spot can diffuse, implied vol can mean-revert, and
time-to-expiry can decay while every price and Greek updates live.

---

## What it does

**Models**
- **Black–Scholes–Merton** closed form (European), with a continuous dividend
  yield `q` — so it covers equities, indices, and FX.
- **Cox–Ross–Rubinstein binomial lattice** (American), with early-exercise
  handling that closed-form BS cannot express.
- **Monte Carlo** (European payoffs) with **antithetic variates** and a
  **control variate**, reporting a sample standard error.

**Greeks** — delta, gamma, vega, theta, rho, plus the second-order cross Greeks
**vanna** (`∂²V/∂S∂σ`) and **volga / vomma** (`∂²V/∂σ²`). Analytic for
Black–Scholes; read off the early lattice nodes (delta/gamma/theta) plus central
differences (vega/rho) for the binomial tree; common-random-number finite
differences for Monte Carlo.

**Implied volatility** — a safeguarded Newton solver that inverts a market price
back to a vol, guaranteed to converge whenever the price is inside the
no-arbitrage bounds.

**Real-time feed** — a pluggable `MarketFeed`. The default `SimulatedFeed`
evolves the market (GBM spot + mean-reverting vol) so the demo is self-contained
and reproducible; `CallbackFeed` is the drop-in seam for a live data source.

---

## Numerical stability — the interesting part

These are the decisions that keep the engine accurate where textbook formulas
quietly fail:

- **`N(x)` via `erfc`, not `1 + erf`.** The normal CDF is computed as
  `0.5 * erfc(-x/√2)`. In the left tail `erf(x) → -1`, so `1 + erf(x)` loses all
  significant digits to cancellation; `erfc` evaluates the small tail
  probability directly and stays accurate to full precision. `N(-10)` comes back
  as `7.6e-24`, not `0`. See [`src/math.cpp`](src/math.cpp).

- **Degenerate limits are handled explicitly.** As `T → 0` or `σ → 0` the
  `d1/d2` formulas divide by zero. Every pricer detects these and returns the
  deterministic (discounted-intrinsic) value instead of `NaN`.
  See [`src/black_scholes.cpp`](src/black_scholes.cpp).

- **Safeguarded implied-vol solver.** Pure Newton diverges when vega is tiny
  (deep OTM / near expiry). The solver keeps a sign-changing bracket and falls
  back to bisection whenever a Newton step would leave it or vega collapses — the
  classic `rtsafe` strategy — so it always converges. It round-trips to `1e-5`
  across a stress grid of moneyness × maturity × vol, including the corners.
  See [`src/implied_vol.cpp`](src/implied_vol.cpp).

- **Exact antithetic sampling.** Monte Carlo draws normals by inverse transform,
  `Z = Φ⁻¹(u)`, so the antithetic partner `Φ⁻¹(1-u) = -Z` is exact rather than
  approximate. Greeks reuse the same draws (common random numbers) so finite
  differences aren't swamped by sampling noise.
  See [`src/monte_carlo.cpp`](src/monte_carlo.cpp).

- **Variance-cancelling finite differences.** Binomial vega/rho use central
  differences at the *same* step count, so the `O(1/N)` lattice bias is
  common-mode and largely cancels.

The live dashboard surfaces two correctness checks every frame: the **implied
vol recovered from each call price** (round-trips to the feed's vol for European
options), and the **put–call parity residual** (≈ `1e-14` for European; non-zero
for American, because parity is a European-only relation).

---

## Layout

```
include/og/        public headers
  types.hpp          contracts, market inputs, Greeks, conventions
  math.hpp           norm_pdf / norm_cdf / norm_inv_cdf
  black_scholes.hpp  European closed form + analytic Greeks
  binomial.hpp       CRR lattice (American)
  monte_carlo.hpp    variance-reduced Monte Carlo
  implied_vol.hpp    safeguarded Newton IV solver
  pricer.hpp         unified Engine façade (method dispatch)
  feed.hpp           MarketFeed: SimulatedFeed + CallbackFeed
  terminal.hpp       ANSI / cursor / non-blocking keyboard
src/                 implementations + main.cpp (the TUI driver)
tests/               header-only harness + unit tests
```

The engine (`og_core`) has **no third-party dependencies** — just the C++20
standard library. The test harness is a ~60-line self-registering header, also
dependency-free.

---

## Build

Requires a C++20 compiler. Three options:

### 1. PowerShell script (Windows / MinGW-w64, no make or cmake needed)

```powershell
./build.ps1            # build app + tests into ./bin
./build.ps1 -Test      # build, then run the test suite
./build.ps1 -Run       # build, then print a snapshot frame
```

It auto-detects an MSYS2 / MinGW-w64 `g++`, prepends its `bin` to `PATH` (so the
compiler driver finds its DLLs), and **statically links** the runtime so the
resulting `bin/option_greeks.exe` runs in any shell. Override the compiler with
`-Compiler C:\path\to\g++.exe`.

### 2. CMake (cross-platform)

```sh
cmake -B build
cmake --build build
ctest --test-dir build --output-on-failure
./build/option_greeks
```

### 3. Make (Linux / macOS / MSYS2 or Git Bash)

```sh
make            # build app + tests
make check      # run tests
make run        # launch the live TUI
```

---

## Run

Launch with no arguments for the **live dashboard**:

```sh
./bin/option_greeks
```

Live keys: `q` quit · `space` pause · `a` toggle European/American · `m` cycle
pricing method · `+` / `-` nudge vol.

For non-interactive use (piping, CI, a console without ANSI), `--snapshot`
prints one plain-text frame and exits; `--frames N` prints `N` evolving frames.

### Options

```
Market:  --spot --rate --div --vol --expiry
Chain:   --strikes N (odd)  --step V  --style euro|american  --method auto|bs|binomial|mc
Numerics: --steps N (binomial)  --paths N (monte carlo)  --seed N
Run:     --fps F  --snapshot  --frames N  --no-color  --help
```

Examples:

```sh
./bin/option_greeks --style american --method binomial --steps 1200
./bin/option_greeks --method mc --paths 200000 --strikes 7
./bin/option_greeks --spot 4200 --step 25 --vol 0.18 --expiry 0.08
```

`--method auto` (the default) picks closed-form Black–Scholes for European
exercise and the binomial lattice for American.

---

## Plugging in live market data

`SimulatedFeed` is the default so the demo needs no network or API keys. To drive
the engine from real quotes, implement the source callback for `CallbackFeed`:

```cpp
og::feed::CallbackFeed feed([]{
    og::MarketInputs m;
    m.spot       = latest_spot();      // from your REST poll / websocket cache
    m.rate       = risk_free_rate();
    m.dividend   = dividend_yield();
    m.volatility = atm_implied_vol();  // or invert a quoted price with og::iv
    return m;
});
```

The engine and TUI are transport-agnostic — anything that can return a
`MarketInputs` snapshot works.

---

## Tests

25 cases / 500+ assertions covering: normal-function accuracy (including the deep
tail), Black–Scholes reference values and put–call parity, analytic Greeks vs
finite differences, binomial → Black–Scholes convergence, the American
early-exercise premium, Monte Carlo agreement within sampling error and `1/√N`
error scaling, variance reduction actually reducing variance, and implied-vol
round-trips across a stress grid plus no-arbitrage rejection.

```
make check          # or ./build.ps1 -Test, or ctest --test-dir build
```

---

## Scope and limitations

- Monte Carlo prices **European** payoffs (no early exercise); `Auto` therefore
  never selects it for American contracts. The terminal-distribution sampler is
  exact for vanilla European options — path generation would be the next step for
  path-dependent exotics.
- Implied vol is inverted against the **European** Black–Scholes model, the
  market convention for quoted IV.
- A flat term structure / single vol is assumed (no vol surface or curve). The
  `MarketInputs` seam is where a surface lookup would slot in.
