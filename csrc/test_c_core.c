#include "lob.h"
#include "options.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>

static void test_lob_matching_and_fifo(void) {
    LimitOrderBook *book = lob_create();
    assert(book != NULL);

    LobTrade trades[16];
    /* Two asks at 10050 ticks: order 1 (qty 10) then order 2 (qty 15) */
    assert(lob_add_limit(book, 1, LOB_SELL, 10050, 10, trades, 16) == 0);
    assert(lob_add_limit(book, 2, LOB_SELL, 10050, 15, trades, 16) == 0);
    assert(lob_add_limit(book, 3, LOB_BUY, 10040, 20, trades, 16) == 0);

    int64_t bid_p = 0, bid_q = 0, ask_p = 0, ask_q = 0;
    assert(lob_best_bid(book, &bid_p, &bid_q) && bid_p == 10040 && bid_q == 20);
    assert(lob_best_ask(book, &ask_p, &ask_q) && ask_p == 10050 && ask_q == 25);
    assert(lob_spread(book) == 10);

    /* Aggressive buy of 18 at 10055 must fill order 1 completely (10) then order 2 partially (8) */
    int32_t n = lob_add_limit(book, 4, LOB_BUY, 10055, 18, trades, 16);
    assert(n == 2);
    assert(trades[0].sell_order_id == 1 && trades[0].qty == 10 && trades[0].price_ticks == 10050);
    assert(trades[1].sell_order_id == 2 && trades[1].qty == 8 && trades[1].price_ticks == 10050);

    /* Remaining qty on order 2 is 7; reduce it to 5 in place */
    assert(lob_modify(book, 2, 10050, 5, trades, 16) == 0);
    assert(lob_best_ask(book, &ask_p, &ask_q) && ask_p == 10050 && ask_q == 5);

    /* Cancel order 3 */
    assert(lob_cancel(book, 3) == true);
    assert(lob_cancel(book, 999) == false);
    assert(lob_active_orders(book) == 1);
    assert(lob_total_volume(book) == 18);

    lob_destroy(book);
    printf("[PASS] test_lob_matching_and_fifo\n");
}

static void test_options_and_iv(void) {
    double s = 100.0, k = 105.0, r = 0.05, q = 0.01, vol = 0.25, t = 1.0;
    BsResult c = bs_price_and_greeks(s, k, r, q, vol, t, OPT_CALL);
    BsResult p = bs_price_and_greeks(s, k, r, q, vol, t, OPT_PUT);

    /* Put-Call Parity: C - P = S*e^{-qT} - K*e^{-rT} */
    double parity_lhs = c.price - p.price;
    double parity_rhs = s * exp(-q * t) - k * exp(-r * t);
    assert(fabs(parity_lhs - parity_rhs) < 1e-10);

    /* Finite-difference Delta & Gamma check */
    double eps = 1e-4;
    double c_up = bs_price_and_greeks(s + eps, k, r, q, vol, t, OPT_CALL).price;
    double c_dn = bs_price_and_greeks(s - eps, k, r, q, vol, t, OPT_CALL).price;
    double fd_delta = (c_up - c_dn) / (2.0 * eps);
    double fd_gamma = (c_up - 2.0 * c.price + c_dn) / (eps * eps);
    assert(fabs(c.delta - fd_delta) < 1e-6);
    assert(fabs(c.gamma - fd_gamma) < 1e-5);

    /* American Put >= European Put */
    double eur_put = crr_binomial_price(s, k, r, q, vol, t, OPT_PUT, false, 400);
    double ame_put = crr_binomial_price(s, k, r, q, vol, t, OPT_PUT, true, 400);
    assert(fabs(eur_put - p.price) < 0.02);
    assert(ame_put >= eur_put - 1e-12);

    /* Antithetic Monte Carlo within 3.5 standard errors */
    McResult mc = mc_european_price(s, k, r, q, vol, t, OPT_CALL, 200000, 42ULL);
    assert(fabs(mc.price - c.price) < 3.5 * mc.std_error);

    /* Implied volatility round-trip */
    double iv = implied_volatility(c.price, s, k, r, q, t, OPT_CALL, 1e-12, 100);
    assert(fabs(iv - vol) < 1e-9);

    printf("[PASS] test_options_and_iv (C=%.4f, P_am=%.4f, IV_err=%.2e)\n",
           c.price, ame_put, fabs(iv - vol));
}

int main(void) {
    test_lob_matching_and_fifo();
    test_options_and_iv();
    return 0;
}
