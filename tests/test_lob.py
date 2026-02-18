from __future__ import annotations

import math

import numpy as np
from lob_pricer import LimitOrderBook, Side


def test_lob_price_time_priority_and_invariants() -> None:
    book = LimitOrderBook()
    assert book.add_limit(1, Side.SELL, 10050, 10) == []
    assert book.add_limit(2, Side.SELL, 10050, 20) == []
    assert book.add_limit(3, Side.BUY, 10040, 15) == []

    assert book.best_bid == (10040, 15)
    assert book.best_ask == (10050, 30)
    assert book.spread == 10
    assert math.isclose(book.mid_price, 10045.0)

    trades = book.add_limit(4, Side.BUY, 10050, 18)
    assert len(trades) == 2
    assert trades[0].sell_order_id == 1 and trades[0].qty == 10
    assert trades[1].sell_order_id == 2 and trades[1].qty == 8
    assert book.best_ask == (10050, 12)
    assert book.total_volume == 18
    assert math.isclose(book.vwap, 10050.0)


def test_lob_random_event_stream_invariants() -> None:
    rng = np.random.default_rng(7)
    book = LimitOrderBook()
    live_ids: list[int] = []
    next_id = 1
    traded_qty = 0

    for _ in range(5_000):
        action = float(rng.random())
        if action < 0.72 or not live_ids:
            side = Side.BUY if rng.random() < 0.5 else Side.SELL
            price = int(10_000 + rng.integers(-25, 26))
            qty = int(rng.integers(1, 50))
            trades = book.add_limit(next_id, side, price, qty)
            traded_qty += sum(t.qty for t in trades)
            live_ids.append(next_id)
            next_id += 1
        elif action < 0.90:
            idx = int(rng.integers(0, len(live_ids)))
            oid = live_ids.pop(idx)
            book.cancel(oid)
        else:
            side = Side.BUY if rng.random() < 0.5 else Side.SELL
            qty = int(rng.integers(1, 30))
            trades = book.execute_market(next_id, side, qty)
            traded_qty += sum(t.qty for t in trades)
            next_id += 1

        bid, ask = book.best_bid, book.best_ask
        if bid is not None and ask is not None:
            assert bid[0] < ask[0], f"Crossed book: bid={bid}, ask={ask}"

    assert book.total_volume == traded_qty
