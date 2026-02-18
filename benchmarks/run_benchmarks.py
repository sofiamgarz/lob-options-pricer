from __future__ import annotations

import time

import numpy as np
from lob_pricer import (
    LimitOrderBook,
    OptionType,
    Side,
    batch_black_scholes,
    binomial_crr,
    monte_carlo,
)
from lob_pricer.options import (
    py_black_scholes_price,
    py_crr_binomial,
    py_monte_carlo_european,
)


def main() -> None:
    rng = np.random.default_rng(42)

    # 1. Limit Order Book throughput (200k events)
    n_events = 200_000
    sides = rng.integers(0, 2, size=n_events)
    prices = 10_000 + rng.integers(-40, 41, size=n_events)
    qtys = rng.integers(1, 100, size=n_events)
    book = LimitOrderBook()

    t0 = time.perf_counter()
    for i in range(n_events):
        book.add_limit(i + 1, Side(int(sides[i])), int(prices[i]), int(qtys[i]))
    dt_lob = time.perf_counter() - t0
    print(f"LOB throughput (via ctypes): {n_events / dt_lob:,.0f} orders/sec ({dt_lob:.3f}s)")

    # 2. Black-Scholes batch (100,000 options)
    n_opt = 100_000
    spots = rng.uniform(70.0, 130.0, size=n_opt)
    strikes = np.full(n_opt, 100.0)
    rates = np.full(n_opt, 0.05)
    divs = np.zeros(n_opt)
    vols = rng.uniform(0.15, 0.45, size=n_opt)
    mats = rng.uniform(0.1, 2.0, size=n_opt)
    types = np.zeros(n_opt, dtype=np.int32)

    t0 = time.perf_counter()
    _ = batch_black_scholes(spots, strikes, rates, divs, vols, mats, types)
    dt_bs_c = time.perf_counter() - t0

    t0 = time.perf_counter()
    _ = [
        py_black_scholes_price(
            float(spots[i]), 100.0, 0.05, 0.0, float(vols[i]), float(mats[i]), OptionType.CALL
        )
        for i in range(n_opt)
    ]
    dt_bs_py = time.perf_counter() - t0
    print(
        f"Black-Scholes 100k: C={dt_bs_c * 1e3:.2f}ms | Py={dt_bs_py * 1e3:.2f}ms "
        f"| Speedup={dt_bs_py / dt_bs_c:.1f}x"
    )

    # 3. CRR Binomial Tree (N=500 American Put)
    t0 = time.perf_counter()
    _ = binomial_crr(100.0, 105.0, 0.05, 0.25, 1.0, OptionType.PUT, american=True, steps=500)
    dt_crr_c = time.perf_counter() - t0

    t0 = time.perf_counter()
    _ = py_crr_binomial(100.0, 105.0, 0.05, 0.0, 0.25, 1.0, OptionType.PUT, True, 500)
    dt_crr_py = time.perf_counter() - t0
    print(
        f"CRR Binomial (N=500 Am. Put): C={dt_crr_c * 1e3:.2f}ms | Py={dt_crr_py * 1e3:.2f}ms "
        f"| Speedup={dt_crr_py / dt_crr_c:.1f}x"
    )

    # 4. Antithetic Monte Carlo (500,000 paths)
    t0 = time.perf_counter()
    _ = monte_carlo(100.0, 105.0, 0.05, 0.25, 1.0, OptionType.CALL, n_paths=500_000, seed=42)
    dt_mc_c = time.perf_counter() - t0

    t0 = time.perf_counter()
    _ = py_monte_carlo_european(100.0, 105.0, 0.05, 0.0, 0.25, 1.0, OptionType.CALL, 500_000, 42)
    dt_mc_py = time.perf_counter() - t0
    print(
        f"Monte Carlo (500k paths): C={dt_mc_c * 1e3:.2f}ms | Py={dt_mc_py * 1e3:.2f}ms "
        f"| Speedup={dt_mc_py / dt_mc_c:.1f}x"
    )


if __name__ == "__main__":
    main()
