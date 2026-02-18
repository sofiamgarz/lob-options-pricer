#include "lob.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct OrderNode {
    uint64_t order_id;
    LobSide side;
    int64_t price_ticks;
    int64_t qty;
    struct OrderNode *prev;
    struct OrderNode *next;
    struct PriceLevel *level;
    struct OrderNode *hash_next;
} OrderNode;

typedef struct PriceLevel {
    int64_t price_ticks;
    int64_t total_qty;
    uint32_t order_count;
    OrderNode *head;
    OrderNode *tail;
    struct PriceLevel *prev;
    struct PriceLevel *next;
} PriceLevel;

#define HASH_BUCKETS 131072U /* 2^17 */

struct LimitOrderBook {
    PriceLevel *bids_head; /* Descending by price (highest first) */
    PriceLevel *asks_head; /* Ascending by price (lowest first) */
    OrderNode **order_table;
    uint64_t active_orders;
    uint64_t total_volume;
    double cumulative_notional;
};

static inline uint32_t hash_order_id(uint64_t id) {
    id ^= id >> 33;
    id *= 0xff51afd7ed558ccdULL;
    id ^= id >> 33;
    id *= 0xc4ceb9fe1a85ec53ULL;
    id ^= id >> 33;
    return (uint32_t)(id & (HASH_BUCKETS - 1U));
}

static void hash_insert(LimitOrderBook *book, OrderNode *node) {
    uint32_t idx = hash_order_id(node->order_id);
    node->hash_next = book->order_table[idx];
    book->order_table[idx] = node;
}

static OrderNode *hash_find(const LimitOrderBook *book, uint64_t order_id) {
    uint32_t idx = hash_order_id(order_id);
    OrderNode *cur = book->order_table[idx];
    while (cur) {
        if (cur->order_id == order_id) return cur;
        cur = cur->hash_next;
    }
    return NULL;
}

static void hash_remove(LimitOrderBook *book, OrderNode *target) {
    uint32_t idx = hash_order_id(target->order_id);
    OrderNode **pp = &book->order_table[idx];
    while (*pp) {
        if (*pp == target) {
            *pp = target->hash_next;
            target->hash_next = NULL;
            return;
        }
        pp = &(*pp)->hash_next;
    }
}

static void remove_level(LimitOrderBook *book, LobSide side, PriceLevel *lvl) {
    PriceLevel **head = (side == LOB_BUY) ? &book->bids_head : &book->asks_head;
    if (lvl->prev) {
        lvl->prev->next = lvl->next;
    } else {
        *head = lvl->next;
    }
    if (lvl->next) {
        lvl->next->prev = lvl->prev;
    }
    free(lvl);
}

static void unlink_order(LimitOrderBook *book, OrderNode *node) {
    PriceLevel *lvl = node->level;
    if (node->prev) {
        node->prev->next = node->next;
    } else {
        lvl->head = node->next;
    }
    if (node->next) {
        node->next->prev = node->prev;
    } else {
        lvl->tail = node->prev;
    }
    lvl->total_qty -= node->qty;
    lvl->order_count -= 1;
    book->active_orders -= 1;
    hash_remove(book, node);
    if (lvl->order_count == 0) {
        remove_level(book, node->side, lvl);
    }
    free(node);
}

static PriceLevel *get_or_insert_level(LimitOrderBook *book, LobSide side, int64_t price_ticks) {
    PriceLevel **head = (side == LOB_BUY) ? &book->bids_head : &book->asks_head;
    PriceLevel *cur = *head;
    PriceLevel *prev = NULL;

    while (cur) {
        if (cur->price_ticks == price_ticks) return cur;
        if ((side == LOB_BUY && cur->price_ticks < price_ticks) ||
            (side == LOB_SELL && cur->price_ticks > price_ticks)) {
            break;
        }
        prev = cur;
        cur = cur->next;
    }

    PriceLevel *lvl = (PriceLevel *)calloc(1, sizeof(PriceLevel));
    if (!lvl) return NULL;
    lvl->price_ticks = price_ticks;
    lvl->prev = prev;
    lvl->next = cur;
    if (prev) {
        prev->next = lvl;
    } else {
        *head = lvl;
    }
    if (cur) {
        cur->prev = lvl;
    }
    return lvl;
}

static int32_t match_against_book(
    LimitOrderBook *book,
    uint64_t order_id,
    LobSide side,
    bool is_market,
    int64_t limit_price,
    int64_t *remaining_qty,
    LobTrade *trades_out,
    int32_t max_trades
) {
    int32_t trade_count = 0;
    PriceLevel **opp_head = (side == LOB_BUY) ? &book->asks_head : &book->bids_head;

    while (*remaining_qty > 0 && *opp_head != NULL) {
        PriceLevel *best = *opp_head;
        if (!is_market) {
            if (side == LOB_BUY && best->price_ticks > limit_price) break;
            if (side == LOB_SELL && best->price_ticks < limit_price) break;
        }

        while (*remaining_qty > 0 && best->head != NULL) {
            OrderNode *resting = best->head;
            int64_t fill_qty = (*remaining_qty < resting->qty) ? *remaining_qty : resting->qty;

            if (trades_out && trade_count < max_trades) {
                LobTrade *t = &trades_out[trade_count];
                t->buy_order_id = (side == LOB_BUY) ? order_id : resting->order_id;
                t->sell_order_id = (side == LOB_SELL) ? order_id : resting->order_id;
                t->price_ticks = best->price_ticks;
                t->qty = fill_qty;
            }
            trade_count++;

            book->total_volume += (uint64_t)fill_qty;
            book->cumulative_notional += (double)best->price_ticks * (double)fill_qty;

            *remaining_qty -= fill_qty;
            resting->qty -= fill_qty;
            best->total_qty -= fill_qty;

            if (resting->qty == 0) {
                /* Unlink fully filled resting order */
                best->head = resting->next;
                if (best->head) {
                    best->head->prev = NULL;
                } else {
                    best->tail = NULL;
                }
                best->order_count -= 1;
                book->active_orders -= 1;
                hash_remove(book, resting);
                free(resting);
            }
        }

        if (best->order_count == 0) {
            remove_level(book, (side == LOB_BUY) ? LOB_SELL : LOB_BUY, best);
        }
    }

    return trade_count;
}

LimitOrderBook *lob_create(void) {
    LimitOrderBook *book = (LimitOrderBook *)calloc(1, sizeof(LimitOrderBook));
    if (!book) return NULL;
    book->order_table = (OrderNode **)calloc(HASH_BUCKETS, sizeof(OrderNode *));
    if (!book->order_table) {
        free(book);
        return NULL;
    }
    return book;
}

void lob_destroy(LimitOrderBook *book) {
    if (!book) return;
    PriceLevel *heads[2] = {book->bids_head, book->asks_head};
    for (int s = 0; s < 2; s++) {
        PriceLevel *lvl = heads[s];
        while (lvl) {
            OrderNode *cur = lvl->head;
            while (cur) {
                OrderNode *next = cur->next;
                free(cur);
                cur = next;
            }
            PriceLevel *next_lvl = lvl->next;
            free(lvl);
            lvl = next_lvl;
        }
    }
    free(book->order_table);
    free(book);
}

int32_t lob_add_limit(
    LimitOrderBook *book,
    uint64_t order_id,
    LobSide side,
    int64_t price_ticks,
    int64_t qty,
    LobTrade *trades_out,
    int32_t max_trades
) {
    if (!book || qty <= 0 || price_ticks <= 0) return -1;
    if (hash_find(book, order_id) != NULL) return -2; /* duplicate order id */

    int64_t remaining = qty;
    int32_t trades = match_against_book(
        book, order_id, side, false, price_ticks, &remaining, trades_out, max_trades
    );

    if (remaining > 0) {
        PriceLevel *lvl = get_or_insert_level(book, side, price_ticks);
        if (!lvl) return -3;
        OrderNode *node = (OrderNode *)calloc(1, sizeof(OrderNode));
        if (!node) return -3;
        node->order_id = order_id;
        node->side = side;
        node->price_ticks = price_ticks;
        node->qty = remaining;
        node->level = lvl;
        node->prev = lvl->tail;
        if (lvl->tail) {
            lvl->tail->next = node;
        } else {
            lvl->head = node;
        }
        lvl->tail = node;
        lvl->total_qty += remaining;
        lvl->order_count += 1;
        book->active_orders += 1;
        hash_insert(book, node);
    }

    return trades;
}

int32_t lob_execute_market(
    LimitOrderBook *book,
    uint64_t order_id,
    LobSide side,
    int64_t qty,
    LobTrade *trades_out,
    int32_t max_trades
) {
    if (!book || qty <= 0) return -1;
    int64_t remaining = qty;
    return match_against_book(book, order_id, side, true, 0, &remaining, trades_out, max_trades);
}

bool lob_cancel(LimitOrderBook *book, uint64_t order_id) {
    if (!book) return false;
    OrderNode *node = hash_find(book, order_id);
    if (!node) return false;
    unlink_order(book, node);
    return true;
}

int32_t lob_modify(
    LimitOrderBook *book,
    uint64_t order_id,
    int64_t new_price_ticks,
    int64_t new_qty,
    LobTrade *trades_out,
    int32_t max_trades
) {
    if (!book || new_price_ticks <= 0) return -1;
    OrderNode *node = hash_find(book, order_id);
    if (!node) return -2;

    if (new_qty <= 0) {
        unlink_order(book, node);
        return 0;
    }

    /* Downward quantity modification at the same price preserves FIFO time priority */
    if (new_price_ticks == node->price_ticks && new_qty <= node->qty) {
        int64_t delta = node->qty - new_qty;
        node->qty = new_qty;
        node->level->total_qty -= delta;
        return 0;
    }

    LobSide side = node->side;
    unlink_order(book, node);
    return lob_add_limit(book, order_id, side, new_price_ticks, new_qty, trades_out, max_trades);
}

bool lob_best_bid(const LimitOrderBook *book, int64_t *price_out, int64_t *qty_out) {
    if (!book || !book->bids_head) return false;
    if (price_out) *price_out = book->bids_head->price_ticks;
    if (qty_out) *qty_out = book->bids_head->total_qty;
    return true;
}

bool lob_best_ask(const LimitOrderBook *book, int64_t *price_out, int64_t *qty_out) {
    if (!book || !book->asks_head) return false;
    if (price_out) *price_out = book->asks_head->price_ticks;
    if (qty_out) *qty_out = book->asks_head->total_qty;
    return true;
}

double lob_mid_price(const LimitOrderBook *book) {
    if (!book || !book->bids_head || !book->asks_head) return NAN;
    return 0.5 * ((double)book->bids_head->price_ticks + (double)book->asks_head->price_ticks);
}

int64_t lob_spread(const LimitOrderBook *book) {
    if (!book || !book->bids_head || !book->asks_head) return -1;
    return book->asks_head->price_ticks - book->bids_head->price_ticks;
}

double lob_vwap(const LimitOrderBook *book) {
    if (!book || book->total_volume == 0) return NAN;
    return book->cumulative_notional / (double)book->total_volume;
}

uint64_t lob_total_volume(const LimitOrderBook *book) {
    return book ? book->total_volume : 0;
}

uint64_t lob_active_orders(const LimitOrderBook *book) {
    return book ? book->active_orders : 0;
}

int32_t lob_depth(
    const LimitOrderBook *book,
    LobSide side,
    LobLevelSummary *levels_out,
    int32_t max_levels
) {
    if (!book || !levels_out || max_levels <= 0) return 0;
    const PriceLevel *cur = (side == LOB_BUY) ? book->bids_head : book->asks_head;
    int32_t count = 0;
    while (cur && count < max_levels) {
        levels_out[count].price_ticks = cur->price_ticks;
        levels_out[count].total_qty = cur->total_qty;
        levels_out[count].order_count = cur->order_count;
        count++;
        cur = cur->next;
    }
    return count;
}
