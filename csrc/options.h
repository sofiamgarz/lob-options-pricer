#ifndef QUANTCORE_OPTIONS_H
#define QUANTCORE_OPTIONS_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    OPT_CALL = 0,
    OPT_PUT = 1
} OptionType;

typedef struct {
    double price;
    double delta;
    double gamma;
    double vega;   /* per 1.0 (100%) vol move */
    double theta;  /* per year */
    double rho;    /* per 1.0 (100%) rate move */
} BsResult;

typedef struct {
    double price;
    double std_error;
} McResult;

BsResult bs_price_and_greeks(
    double spot,
    double strike,
    double rate,
    double div_yield,
    double vol,
    double maturity,
    OptionType type
);

void bs_price_batch(
    const double *spots,
    const double *strikes,
    const double *rates,
    const double *div_yields,
    const double *vols,
    const double *maturities,
    const int32_t *types,
    int32_t n,
    double *prices_out
);

double crr_binomial_price(
    double spot,
    double strike,
    double rate,
    double div_yield,
    double vol,
    double maturity,
    OptionType type,
    bool is_american,
    int32_t steps
);

McResult mc_european_price(
    double spot,
    double strike,
    double rate,
    double div_yield,
    double vol,
    double maturity,
    OptionType type,
    int32_t n_paths,
    uint64_t seed
);

double implied_volatility(
    double market_price,
    double spot,
    double strike,
    double rate,
    double div_yield,
    double maturity,
    OptionType type,
    double tol,
    int32_t max_iter
);

#ifdef __cplusplus
}
#endif

#endif
