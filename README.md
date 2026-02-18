# C11 Limit Order Book & Options Pricing Engine

A zero-dependency **C11** quantitative finance core exposing two core trading primitives through clean Python `ctypes` bindings:

1. **Price-Time Priority Limit Order Book (`csrc/lob.c`)** — integer-tick matching engine supporting `ADD_LIMIT`, `MARKET`, $O(1)$ expected-time `CANCEL` (hash table + intrusive doubly-linked FIFO queues), priority-preserving downward `MODIFY`, book depth queries, spread, mid-price, and running VWAP.
2. **Options Pricing & Greeks Engine (`csrc/options.c`)** — closed-form Black-Scholes-Merton with analytical Greeks ($\Delta, \Gamma, \mathcal{V}, \Theta, \rho$), Cox-Ross-Rubinstein (CRR) Binomial Tree supporting American early exercise, Antithetic-Variates Monte Carlo (`xoshiro256**` PRNG + Welford online variance), and hybrid Newton-Raphson / bisection Implied Volatility solver.

## Benchmarks (Apple Silicon, `cc -std=c11 -O3`, Python 3.13)

| Workload | C11 Core | Pure Python | Speedup |
| :--- | :---: | :---: | :---: |
| **Limit Order Book (200k limit orders via `ctypes`)** | **416,219 orders/s** (481 ms) | — | — |
| **Black-Scholes Batch (100,000 options)** | **4.34 ms** | 73.46 ms | **16.9x** |
| **CRR Binomial Tree ($N = 500$, American Put)** | **2.83 ms** | 25.87 ms | **9.1x** |
| **Antithetic Monte Carlo (500,000 paths)** | **8.11 ms** | 109.59 ms | **13.5x** |

## Architecture

```text
├── csrc/
│   ├── lob.h / lob.c          # Matching engine (price levels + O(1) order hash table)
│   ├── options.h / options.c  # BSM, Greeks, CRR tree, antithetic MC, hybrid IV solver
│   └── test_c_core.c          # Pure C unit & parity test suite
├── python/lob_pricer/
│   ├── _native.py             # ctypes FFI bindings (.dylib / .so)
│   ├── lob.py                 # Pythonic LimitOrderBook wrapper
│   └── options.py             # Pythonic pricers + pure-Python reference baselines
├── tests/                     # pytest suite (random stream invariants, finite-diff Greeks)
├── benchmarks/run_benchmarks.py
└── Makefile
```

## Build & Test

```bash
# Compile shared library and run C11 tests (-Wall -Wextra -Werror)
make test

# Run Python integration & numerical accuracy tests
pytest -v

# Run C vs. Python benchmarks
PYTHONPATH=python python benchmarks/run_benchmarks.py
```
