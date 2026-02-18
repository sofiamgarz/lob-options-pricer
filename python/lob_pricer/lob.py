from __future__ import annotations

import ctypes
from dataclasses import dataclass
from enum import IntEnum

from ._native import LIB, CLobLevelSummary, CLobTrade


class Side(IntEnum):
    BUY = 0
    SELL = 1


@dataclass(frozen=True)
class Trade:
    buy_order_id: int
    sell_order_id: int
    price_ticks: int
    qty: int


@dataclass(frozen=True)
class LevelSummary:
    price_ticks: int
    total_qty: int
    order_count: int


class LimitOrderBook:
    """Pythonic wrapper over the C11 price-time priority Limit Order Book."""

    def __init__(self, max_trades_per_order: int = 256) -> None:
        self._ptr = LIB.lob_create()
        if not self._ptr:
            raise MemoryError("Failed to allocate C LimitOrderBook")
        self._max_trades = max_trades_per_order
        self._trade_buf = (CLobTrade * max_trades_per_order)()

    def __del__(self) -> None:
        if getattr(self, "_ptr", None):
            LIB.lob_destroy(self._ptr)
            self._ptr = None

    def _extract_trades(self, n: int) -> list[Trade]:
        if n < 0:
            raise ValueError(f"Order operation failed with error code {n}")
        limit = min(n, self._max_trades)
        return [
            Trade(
                buy_order_id=int(self._trade_buf[i].buy_order_id),
                sell_order_id=int(self._trade_buf[i].sell_order_id),
                price_ticks=int(self._trade_buf[i].price_ticks),
                qty=int(self._trade_buf[i].qty),
            )
            for i in range(limit)
        ]

    def add_limit(self, order_id: int, side: Side, price_ticks: int, qty: int) -> list[Trade]:
        n = LIB.lob_add_limit(
            self._ptr, order_id, int(side), price_ticks, qty, self._trade_buf, self._max_trades
        )
        return self._extract_trades(n)

    def execute_market(self, order_id: int, side: Side, qty: int) -> list[Trade]:
        n = LIB.lob_execute_market(
            self._ptr, order_id, int(side), qty, self._trade_buf, self._max_trades
        )
        return self._extract_trades(n)

    def cancel(self, order_id: int) -> bool:
        return bool(LIB.lob_cancel(self._ptr, order_id))

    def modify(self, order_id: int, new_price_ticks: int, new_qty: int) -> list[Trade]:
        n = LIB.lob_modify(
            self._ptr, order_id, new_price_ticks, new_qty, self._trade_buf, self._max_trades
        )
        return self._extract_trades(n)

    @property
    def best_bid(self) -> tuple[int, int] | None:
        p, q = ctypes.c_int64(), ctypes.c_int64()
        if LIB.lob_best_bid(self._ptr, ctypes.byref(p), ctypes.byref(q)):
            return (int(p.value), int(q.value))
        return None

    @property
    def best_ask(self) -> tuple[int, int] | None:
        p, q = ctypes.c_int64(), ctypes.c_int64()
        if LIB.lob_best_ask(self._ptr, ctypes.byref(p), ctypes.byref(q)):
            return (int(p.value), int(q.value))
        return None

    @property
    def mid_price(self) -> float:
        return float(LIB.lob_mid_price(self._ptr))

    @property
    def spread(self) -> int | None:
        s = int(LIB.lob_spread(self._ptr))
        return None if s < 0 else s

    @property
    def vwap(self) -> float:
        return float(LIB.lob_vwap(self._ptr))

    @property
    def total_volume(self) -> int:
        return int(LIB.lob_total_volume(self._ptr))

    @property
    def active_orders(self) -> int:
        return int(LIB.lob_active_orders(self._ptr))

    def depth(self, side: Side, max_levels: int = 10) -> list[LevelSummary]:
        buf = (CLobLevelSummary * max_levels)()
        n = LIB.lob_depth(self._ptr, int(side), buf, max_levels)
        return [
            LevelSummary(
                price_ticks=int(buf[i].price_ticks),
                total_qty=int(buf[i].total_qty),
                order_count=int(buf[i].order_count),
            )
            for i in range(n)
        ]
