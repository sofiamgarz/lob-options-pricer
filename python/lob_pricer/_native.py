from __future__ import annotations

import ctypes
import platform
from pathlib import Path


class CLobTrade(ctypes.Structure):
    _fields_ = [
        ("buy_order_id", ctypes.c_uint64),
        ("sell_order_id", ctypes.c_uint64),
        ("price_ticks", ctypes.c_int64),
        ("qty", ctypes.c_int64),
    ]


class CLobLevelSummary(ctypes.Structure):
    _fields_ = [
        ("price_ticks", ctypes.c_int64),
        ("total_qty", ctypes.c_int64),
        ("order_count", ctypes.c_uint32),
    ]


class CBsResult(ctypes.Structure):
    _fields_ = [
        ("price", ctypes.c_double),
        ("delta", ctypes.c_double),
        ("gamma", ctypes.c_double),
        ("vega", ctypes.c_double),
        ("theta", ctypes.c_double),
        ("rho", ctypes.c_double),
    ]


class CMcResult(ctypes.Structure):
    _fields_ = [
        ("price", ctypes.c_double),
        ("std_error", ctypes.c_double),
    ]


def _load_library() -> ctypes.CDLL:
    root = Path(__file__).resolve().parents[2]
    ext = "dylib" if platform.system() == "Darwin" else "so"
    lib_path = root / f"libquantcore.{ext}"
    if not lib_path.exists():
        raise FileNotFoundError(
            f"Compiled shared library not found at {lib_path}. Run `make` first."
        )
    lib = ctypes.CDLL(str(lib_path))

    # LOB signatures
    lib.lob_create.restype = ctypes.c_void_p
    lib.lob_destroy.argtypes = [ctypes.c_void_p]
    lib.lob_add_limit.argtypes = [
        ctypes.c_void_p,
        ctypes.c_uint64,
        ctypes.c_int32,
        ctypes.c_int64,
        ctypes.c_int64,
        ctypes.POINTER(CLobTrade),
        ctypes.c_int32,
    ]
    lib.lob_add_limit.restype = ctypes.c_int32

    lib.lob_execute_market.argtypes = [
        ctypes.c_void_p,
        ctypes.c_uint64,
        ctypes.c_int32,
        ctypes.c_int64,
        ctypes.POINTER(CLobTrade),
        ctypes.c_int32,
    ]
    lib.lob_execute_market.restype = ctypes.c_int32

    lib.lob_cancel.argtypes = [ctypes.c_void_p, ctypes.c_uint64]
    lib.lob_cancel.restype = ctypes.c_bool

    lib.lob_modify.argtypes = [
        ctypes.c_void_p,
        ctypes.c_uint64,
        ctypes.c_int64,
        ctypes.c_int64,
        ctypes.POINTER(CLobTrade),
        ctypes.c_int32,
    ]
    lib.lob_modify.restype = ctypes.c_int32

    lib.lob_best_bid.argtypes = [
        ctypes.c_void_p,
        ctypes.POINTER(ctypes.c_int64),
        ctypes.POINTER(ctypes.c_int64),
    ]
    lib.lob_best_bid.restype = ctypes.c_bool

    lib.lob_best_ask.argtypes = [
        ctypes.c_void_p,
        ctypes.POINTER(ctypes.c_int64),
        ctypes.POINTER(ctypes.c_int64),
    ]
    lib.lob_best_ask.restype = ctypes.c_bool

    lib.lob_mid_price.argtypes = [ctypes.c_void_p]
    lib.lob_mid_price.restype = ctypes.c_double
    lib.lob_spread.argtypes = [ctypes.c_void_p]
    lib.lob_spread.restype = ctypes.c_int64
    lib.lob_vwap.argtypes = [ctypes.c_void_p]
    lib.lob_vwap.restype = ctypes.c_double
    lib.lob_total_volume.argtypes = [ctypes.c_void_p]
    lib.lob_total_volume.restype = ctypes.c_uint64
    lib.lob_active_orders.argtypes = [ctypes.c_void_p]
    lib.lob_active_orders.restype = ctypes.c_uint64

    lib.lob_depth.argtypes = [
        ctypes.c_void_p,
        ctypes.c_int32,
        ctypes.POINTER(CLobLevelSummary),
        ctypes.c_int32,
    ]
    lib.lob_depth.restype = ctypes.c_int32

    # Options signatures
    lib.bs_price_and_greeks.argtypes = [
        ctypes.c_double,
        ctypes.c_double,
        ctypes.c_double,
        ctypes.c_double,
        ctypes.c_double,
        ctypes.c_double,
        ctypes.c_int32,
    ]
    lib.bs_price_and_greeks.restype = CBsResult

    lib.bs_price_batch.argtypes = [
        ctypes.POINTER(ctypes.c_double),
        ctypes.POINTER(ctypes.c_double),
        ctypes.POINTER(ctypes.c_double),
        ctypes.POINTER(ctypes.c_double),
        ctypes.POINTER(ctypes.c_double),
        ctypes.POINTER(ctypes.c_double),
        ctypes.POINTER(ctypes.c_int32),
        ctypes.c_int32,
        ctypes.POINTER(ctypes.c_double),
    ]

    lib.crr_binomial_price.argtypes = [
        ctypes.c_double,
        ctypes.c_double,
        ctypes.c_double,
        ctypes.c_double,
        ctypes.c_double,
        ctypes.c_double,
        ctypes.c_int32,
        ctypes.c_bool,
        ctypes.c_int32,
    ]
    lib.crr_binomial_price.restype = ctypes.c_double

    lib.mc_european_price.argtypes = [
        ctypes.c_double,
        ctypes.c_double,
        ctypes.c_double,
        ctypes.c_double,
        ctypes.c_double,
        ctypes.c_double,
        ctypes.c_int32,
        ctypes.c_int32,
        ctypes.c_uint64,
    ]
    lib.mc_european_price.restype = CMcResult

    lib.implied_volatility.argtypes = [
        ctypes.c_double,
        ctypes.c_double,
        ctypes.c_double,
        ctypes.c_double,
        ctypes.c_double,
        ctypes.c_double,
        ctypes.c_int32,
        ctypes.c_double,
        ctypes.c_int32,
    ]
    lib.implied_volatility.restype = ctypes.c_double

    return lib


LIB = _load_library()
