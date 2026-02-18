#ifndef QUANTCORE_LOB_H
#define QUANTCORE_LOB_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    LOB_BUY = 0,
    LOB_SELL = 1
} LobSide;

typedef struct {
    uint64_t buy_order_id;
    uint64_t sell_order_id;
    int64_t price_ticks;
    int64_t qty;
} LobTrade;

typedef struct {
    int64_t price_ticks;
    int64_t total_qty;
    uint32_t order_count;
} LobLevelSummary;

typedef struct LimitOrderBook LimitOrderBook;

LimitOrderBook *lob_create(void);
void lob_destroy(LimitOrderBook *book);

/* Add a limit order; matches immediately against opposite side if crossing.
 * Writes up to max_trades executed trades into trades_out and returns trade count.
 */
int32_t lob_add_limit(
    LimitOrderBook *book,
    uint64_t order_id,
    LobSide side,
    int64_t price_ticks,
    int64_t qty,
    LobTrade *trades_out,
    int32_t max_trades
);

/* Execute a market order against resting liquidity. */
int32_t lob_execute_market(
    LimitOrderBook *book,
    uint64_t order_id,
    LobSide side,
    int64_t qty,
    LobTrade *trades_out,
    int32_t max_trades
);

/* Cancel an existing resting order in O(1) expected time. */
bool lob_cancel(LimitOrderBook *book, uint64_t order_id);

/* Modify a resting order. Reducing qty at same price preserves time priority. */
int32_t lob_modify(
    LimitOrderBook *book,
    uint64_t order_id,
    int64_t new_price_ticks,
    int64_t new_qty,
    LobTrade *trades_out,
    int32_t max_trades
);

bool lob_best_bid(const LimitOrderBook *book, int64_t *price_out, int64_t *qty_out);
bool lob_best_ask(const LimitOrderBook *book, int64_t *price_out, int64_t *qty_out);
double lob_mid_price(const LimitOrderBook *book);
int64_t lob_spread(const LimitOrderBook *book);
double lob_vwap(const LimitOrderBook *book);
uint64_t lob_total_volume(const LimitOrderBook *book);
uint64_t lob_active_orders(const LimitOrderBook *book);

int32_t lob_depth(
    const LimitOrderBook *book,
    LobSide side,
    LobLevelSummary *levels_out,
    int32_t max_levels
);

#ifdef __cplusplus
}
#endif

#endif
