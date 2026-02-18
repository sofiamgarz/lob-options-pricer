from __future__ import annotations

import math

import numpy as np
import pytest
from lob_pricer import (
    OptionType,
    batch_black_scholes,
    binomial_crr,
    black_scholes,
    implied_volatility,
    monte_carlo,
)


@pytest.mark.parametrize("strike", [85.0, 100.0, 115.0])
@pytest.mark.parametrize("maturity", [0.25, 1.0, 2.0])
def test_put_call_parity(strike: float, maturity: float) -> None:
    spot, r, q, vol = 100.0, 0.045, 0.015, 0.28
    c = black_scholes(spot, strike, r, vol, maturity, OptionType.CALL, div_yield=q)
    p = black_scholes(spot, strike, r, vol, maturity, OptionType.PUT, div_yield=q)
    lhs = c.price - p.price
    rhs = spot * math.exp(-q * maturity) - strike * math.exp(-r * maturity)
    assert math.isclose(lhs, rhs, abs_tol=1e-10)


def test_analytical_greeks_match_finite_differences() -> None:
    s, k, r, q, v, t = 100.0, 102.0, 0.05, 0.01, 0.25, 0.75
    res = black_scholes(s, k, r, v, t, OptionType.CALL, div_yield=q)

    ds, dv, dr, dt = 1e-4, 1e-5, 1e-5, 1e-5
    delta_fd = (
        black_scholes(s + ds, k, r, v, t, OptionType.CALL, q).price
        - black_scholes(s - ds, k, r, v, t, OptionType.CALL, q).price
    ) / (2 * ds)
    gamma_fd = (
        black_scholes(s + ds, k, r, v, t, OptionType.CALL, q).price
        - 2 * res.price
        + black_scholes(s - ds, k, r, v, t, OptionType.CALL, q).price
    ) / (ds**2)
    vega_fd = (
        black_scholes(s, k, r, v + dv, t, OptionType.CALL, q).price
        - black_scholes(s, k, r, v - dv, t, OptionType.CALL, q).price
    ) / (2 * dv)
    rho_fd = (
        black_scholes(s, k, r + dr, v, t, OptionType.CALL, q).price
        - black_scholes(s, k, r - dr, v, t, OptionType.CALL, q).price
    ) / (2 * dr)
    theta_fd = -(
        black_scholes(s, k, r, v, t + dt, OptionType.CALL, q).price
        - black_scholes(s, k, r, v, t - dt, OptionType.CALL, q).price
    ) / (2 * dt)

    assert math.isclose(res.delta, delta_fd, abs_tol=1e-6)
    assert math.isclose(res.gamma, gamma_fd, abs_tol=1e-5)
    assert math.isclose(res.vega, vega_fd, abs_tol=1e-5)
    assert math.isclose(res.rho, rho_fd, abs_tol=1e-5)
    assert math.isclose(res.theta, theta_fd, abs_tol=1e-4)


def test_crr_american_early_exercise_and_mc_and_iv() -> None:
    s, k, r, v, t = 100.0, 110.0, 0.06, 0.25, 1.0
    bs_put = black_scholes(s, k, r, v, t, OptionType.PUT)
    eur_crr = binomial_crr(s, k, r, v, t, OptionType.PUT, american=False, steps=400)
    ame_crr = binomial_crr(s, k, r, v, t, OptionType.PUT, american=True, steps=400)

    assert abs(eur_crr - bs_put.price) < 0.02
    assert ame_crr > eur_crr + 0.2  # Deep ITM put has clear early-exercise premium

    mc = monte_carlo(s, k, r, v, t, OptionType.PUT, n_paths=200_000, seed=42)
    assert abs(mc.price - bs_put.price) < 3.5 * mc.std_error

    iv = implied_volatility(bs_put.price, s, k, r, t, OptionType.PUT)
    assert abs(iv - v) < 1e-9


def test_batch_black_scholes() -> None:
    n = 100
    spots = np.linspace(80.0, 120.0, n)
    strikes = np.full(n, 100.0)
    rates = np.full(n, 0.05)
    divs = np.zeros(n)
    vols = np.full(n, 0.25)
    mats = np.full(n, 1.0)
    types = np.zeros(n, dtype=np.int32)

    batch_prices = batch_black_scholes(spots, strikes, rates, divs, vols, mats, types)
    scalar_0 = black_scholes(float(spots[0]), 100.0, 0.05, 0.25, 1.0, OptionType.CALL).price
    scalar_last = black_scholes(float(spots[-1]), 100.0, 0.05, 0.25, 1.0, OptionType.CALL).price
    assert math.isclose(float(batch_prices[0]), scalar_0, rel_tol=1e-12)
    assert math.isclose(float(batch_prices[-1]), scalar_last, rel_tol=1e-12)
