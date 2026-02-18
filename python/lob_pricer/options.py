from __future__ import annotations

import ctypes
import math
import random
from dataclasses import dataclass
from enum import IntEnum

import numpy as np

from ._native import LIB


class OptionType(IntEnum):
    CALL = 0
    PUT = 1


@dataclass(frozen=True)
class BsResult:
    price: float
    delta: float
    gamma: float
    vega: float
    theta: float
    rho: float


@dataclass(frozen=True)
class McResult:
    price: float
    std_error: float


def black_scholes(
    spot: float,
    strike: float,
    rate: float,
    vol: float,
    maturity: float,
    option_type: OptionType = OptionType.CALL,
    div_yield: float = 0.0,
) -> BsResult:
    r = LIB.bs_price_and_greeks(spot, strike, rate, div_yield, vol, maturity, int(option_type))
    return BsResult(
        price=float(r.price),
        delta=float(r.delta),
        gamma=float(r.gamma),
        vega=float(r.vega),
        theta=float(r.theta),
        rho=float(r.rho),
    )


def batch_black_scholes(
    spots: np.ndarray,
    strikes: np.ndarray,
    rates: np.ndarray,
    div_yields: np.ndarray,
    vols: np.ndarray,
    maturities: np.ndarray,
    types: np.ndarray,
) -> np.ndarray:
    s = np.ascontiguousarray(spots, dtype=np.float64)
    k = np.ascontiguousarray(strikes, dtype=np.float64)
    r = np.ascontiguousarray(rates, dtype=np.float64)
    q = np.ascontiguousarray(div_yields, dtype=np.float64)
    v = np.ascontiguousarray(vols, dtype=np.float64)
    t = np.ascontiguousarray(maturities, dtype=np.float64)
    ty = np.ascontiguousarray(types, dtype=np.int32)
    n = len(s)
    out = np.empty(n, dtype=np.float64)

    LIB.bs_price_batch(
        s.ctypes.data_as(ctypes.POINTER(ctypes.c_double)),
        k.ctypes.data_as(ctypes.POINTER(ctypes.c_double)),
        r.ctypes.data_as(ctypes.POINTER(ctypes.c_double)),
        q.ctypes.data_as(ctypes.POINTER(ctypes.c_double)),
        v.ctypes.data_as(ctypes.POINTER(ctypes.c_double)),
        t.ctypes.data_as(ctypes.POINTER(ctypes.c_double)),
        ty.ctypes.data_as(ctypes.POINTER(ctypes.c_int32)),
        n,
        out.ctypes.data_as(ctypes.POINTER(ctypes.c_double)),
    )
    return out


def binomial_crr(
    spot: float,
    strike: float,
    rate: float,
    vol: float,
    maturity: float,
    option_type: OptionType = OptionType.CALL,
    american: bool = False,
    steps: int = 200,
    div_yield: float = 0.0,
) -> float:
    return float(
        LIB.crr_binomial_price(
            spot, strike, rate, div_yield, vol, maturity, int(option_type), american, steps
        )
    )


def monte_carlo(
    spot: float,
    strike: float,
    rate: float,
    vol: float,
    maturity: float,
    option_type: OptionType = OptionType.CALL,
    n_paths: int = 200_000,
    seed: int = 42,
    div_yield: float = 0.0,
) -> McResult:
    r = LIB.mc_european_price(
        spot, strike, rate, div_yield, vol, maturity, int(option_type), n_paths, seed
    )
    return McResult(price=float(r.price), std_error=float(r.std_error))


def implied_volatility(
    market_price: float,
    spot: float,
    strike: float,
    rate: float,
    maturity: float,
    option_type: OptionType = OptionType.CALL,
    div_yield: float = 0.0,
    tol: float = 1e-10,
    max_iter: int = 100,
) -> float:
    return float(
        LIB.implied_volatility(
            market_price, spot, strike, rate, div_yield, maturity, int(option_type), tol, max_iter
        )
    )


# --- Pure-Python reference implementations for benchmarking ---


def py_black_scholes_price(
    spot: float,
    strike: float,
    rate: float,
    div_yield: float,
    vol: float,
    maturity: float,
    option_type: OptionType,
) -> float:
    sig_t = vol * math.sqrt(maturity)
    d1 = (math.log(spot / strike) + (rate - div_yield + 0.5 * vol * vol) * maturity) / sig_t
    d2 = d1 - sig_t
    cdf = lambda x: 0.5 * math.erfc(-x / math.sqrt(2.0))  # noqa: E731
    disc_r = math.exp(-rate * maturity)
    disc_q = math.exp(-div_yield * maturity)
    if option_type == OptionType.CALL:
        return spot * disc_q * cdf(d1) - strike * disc_r * cdf(d2)
    return strike * disc_r * cdf(-d2) - spot * disc_q * cdf(-d1)


def py_crr_binomial(
    spot: float,
    strike: float,
    rate: float,
    div_yield: float,
    vol: float,
    maturity: float,
    option_type: OptionType,
    american: bool,
    steps: int,
) -> float:
    dt = maturity / steps
    u = math.exp(vol * math.sqrt(dt))
    d = 1.0 / u
    p = (math.exp((rate - div_yield) * dt) - d) / (u - d)
    disc = math.exp(-rate * dt)
    vals = [
        max(spot * (u**j) * (d ** (steps - j)) - strike, 0.0)
        if option_type == OptionType.CALL
        else max(strike - spot * (u**j) * (d ** (steps - j)), 0.0)
        for j in range(steps + 1)
    ]
    for i in range(steps - 1, -1, -1):
        for j in range(i + 1):
            cont = disc * (p * vals[j + 1] + (1.0 - p) * vals[j])
            if american:
                s_ij = spot * (u**j) * (d ** (i - j))
                ex = (
                    max(s_ij - strike, 0.0)
                    if option_type == OptionType.CALL
                    else max(strike - s_ij, 0.0)
                )
                vals[j] = max(cont, ex)
            else:
                vals[j] = cont
    return vals[0]


def py_monte_carlo_european(
    spot: float,
    strike: float,
    rate: float,
    div_yield: float,
    vol: float,
    maturity: float,
    option_type: OptionType,
    n_paths: int,
    seed: int = 42,
) -> float:
    rng = random.Random(seed)
    drift = (rate - div_yield - 0.5 * vol * vol) * maturity
    vol_t = vol * math.sqrt(maturity)
    disc = math.exp(-rate * maturity)
    total = 0.0
    n_pairs = n_paths // 2
    for _ in range(n_pairs):
        z = rng.gauss(0.0, 1.0)
        s1 = spot * math.exp(drift + vol_t * z)
        s2 = spot * math.exp(drift - vol_t * z)
        if option_type == OptionType.CALL:
            total += 0.5 * (max(s1 - strike, 0.0) + max(s2 - strike, 0.0))
        else:
            total += 0.5 * (max(strike - s1, 0.0) + max(strike - s2, 0.0))
    return disc * (total / n_pairs)
