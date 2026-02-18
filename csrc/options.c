#include "options.h"

#include <math.h>
#include <stdlib.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static inline double norm_pdf(double x) {
    return 0.39894228040143267794 * exp(-0.5 * x * x);
}

static inline double norm_cdf(double x) {
    return 0.5 * erfc(-x * 0.70710678118654752440);
}

BsResult bs_price_and_greeks(
    double spot,
    double strike,
    double rate,
    double div_yield,
    double vol,
    double maturity,
    OptionType type
) {
    BsResult res = {0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
    if (maturity <= 0.0 || vol <= 0.0) {
        double intrinsic = (type == OPT_CALL) ? fmax(spot - strike, 0.0) : fmax(strike - spot, 0.0);
        res.price = intrinsic;
        if (type == OPT_CALL) {
            res.delta = (spot > strike) ? 1.0 : 0.0;
        } else {
            res.delta = (spot < strike) ? -1.0 : 0.0;
        }
        return res;
    }

    double sqrt_t = sqrt(maturity);
    double sig_sqrt_t = vol * sqrt_t;
    double d1 = (log(spot / strike) + (rate - div_yield + 0.5 * vol * vol) * maturity) / sig_sqrt_t;
    double d2 = d1 - sig_sqrt_t;

    double disc_r = exp(-rate * maturity);
    double disc_q = exp(-div_yield * maturity);
    double pdf_d1 = norm_pdf(d1);

    res.gamma = (disc_q * pdf_d1) / (spot * sig_sqrt_t);
    res.vega = spot * disc_q * pdf_d1 * sqrt_t;

    if (type == OPT_CALL) {
        double nd1 = norm_cdf(d1);
        double nd2 = norm_cdf(d2);
        res.price = spot * disc_q * nd1 - strike * disc_r * nd2;
        res.delta = disc_q * nd1;
        res.theta = -(spot * disc_q * pdf_d1 * vol) / (2.0 * sqrt_t)
                    - rate * strike * disc_r * nd2
                    + div_yield * spot * disc_q * nd1;
        res.rho = strike * maturity * disc_r * nd2;
    } else {
        double nmd1 = norm_cdf(-d1);
        double nmd2 = norm_cdf(-d2);
        res.price = strike * disc_r * nmd2 - spot * disc_q * nmd1;
        res.delta = -disc_q * nmd1;
        res.theta = -(spot * disc_q * pdf_d1 * vol) / (2.0 * sqrt_t)
                    + rate * strike * disc_r * nmd2
                    - div_yield * spot * disc_q * nmd1;
        res.rho = -strike * maturity * disc_r * nmd2;
    }
    return res;
}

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
) {
    for (int32_t i = 0; i < n; i++) {
        BsResult r = bs_price_and_greeks(
            spots[i],
            strikes[i],
            rates[i],
            div_yields[i],
            vols[i],
            maturities[i],
            (OptionType)types[i]
        );
        prices_out[i] = r.price;
    }
}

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
) {
    if (steps <= 0 || maturity <= 0.0) {
        return (type == OPT_CALL) ? fmax(spot - strike, 0.0) : fmax(strike - spot, 0.0);
    }

    double dt = maturity / (double)steps;
    double u = exp(vol * sqrt(dt));
    double d = 1.0 / u;
    double growth = exp((rate - div_yield) * dt);
    double p = (growth - d) / (u - d);
    double disc = exp(-rate * dt);

    double *values = (double *)malloc((size_t)(steps + 1) * sizeof(double));
    if (!values) return NAN;

    for (int32_t j = 0; j <= steps; j++) {
        double s_t = spot * pow(u, (double)j) * pow(d, (double)(steps - j));
        values[j] = (type == OPT_CALL) ? fmax(s_t - strike, 0.0) : fmax(strike - s_t, 0.0);
    }

    for (int32_t i = steps - 1; i >= 0; i--) {
        for (int32_t j = 0; j <= i; j++) {
            double cont = disc * (p * values[j + 1] + (1.0 - p) * values[j]);
            if (is_american) {
                double s_ij = spot * pow(u, (double)j) * pow(d, (double)(i - j));
                double ex = (type == OPT_CALL) ? fmax(s_ij - strike, 0.0) : fmax(strike - s_ij, 0.0);
                values[j] = fmax(cont, ex);
            } else {
                values[j] = cont;
            }
        }
    }

    double result = values[0];
    free(values);
    return result;
}

/* xoshiro256** fast deterministic PRNG */
typedef struct {
    uint64_t s[4];
} Xoshiro256;

static inline uint64_t rotl64(const uint64_t x, int k) {
    return (x << k) | (x >> (64 - k));
}

static uint64_t splitmix64(uint64_t *state) {
    uint64_t z = (*state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

static void xoshiro_seed(Xoshiro256 *rng, uint64_t seed) {
    for (int i = 0; i < 4; i++) {
        rng->s[i] = splitmix64(&seed);
    }
}

static inline uint64_t xoshiro_next(Xoshiro256 *rng) {
    const uint64_t result = rotl64(rng->s[1] * 5ULL, 7) * 9ULL;
    const uint64_t t = rng->s[1] << 17;
    rng->s[2] ^= rng->s[0];
    rng->s[3] ^= rng->s[1];
    rng->s[1] ^= rng->s[2];
    rng->s[0] ^= rng->s[3];
    rng->s[2] ^= t;
    rng->s[3] = rotl64(rng->s[3], 45);
    return result;
}

static inline double uniform01(Xoshiro256 *rng) {
    /* (0, 1] open at 0 for Box-Muller log safety */
    return ((double)(xoshiro_next(rng) >> 11) + 0.5) * (1.0 / 9007199254740992.0);
}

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
) {
    McResult out = {NAN, NAN};
    if (n_paths < 2) return out;

    int32_t n_pairs = n_paths / 2;
    Xoshiro256 rng;
    xoshiro_seed(&rng, seed);

    double drift = (rate - div_yield - 0.5 * vol * vol) * maturity;
    double vol_sqrt_t = vol * sqrt(maturity);
    double disc = exp(-rate * maturity);

    /* Welford online mean & variance over antithetic pairs */
    double mean = 0.0;
    double m2 = 0.0;

    for (int32_t i = 0; i < n_pairs; i++) {
        double u1 = uniform01(&rng);
        double u2 = uniform01(&rng);
        double z = sqrt(-2.0 * log(u1)) * cos(2.0 * M_PI * u2);

        double s_pos = spot * exp(drift + vol_sqrt_t * z);
        double s_neg = spot * exp(drift - vol_sqrt_t * z);

        double p_pos = (type == OPT_CALL) ? fmax(s_pos - strike, 0.0) : fmax(strike - s_pos, 0.0);
        double p_neg = (type == OPT_CALL) ? fmax(s_neg - strike, 0.0) : fmax(strike - s_neg, 0.0);
        double pair_avg = 0.5 * disc * (p_pos + p_neg);

        double delta = pair_avg - mean;
        mean += delta / (double)(i + 1);
        m2 += delta * (pair_avg - mean);
    }

    double var = (n_pairs > 1) ? (m2 / (double)(n_pairs - 1)) : 0.0;
    out.price = mean;
    out.std_error = sqrt(var / (double)n_pairs);
    return out;
}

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
) {
    if (market_price <= 0.0 || spot <= 0.0 || strike <= 0.0 || maturity <= 0.0) return NAN;

    double low = 1e-6;
    double high = 5.0;
    double f_low = bs_price_and_greeks(spot, strike, rate, div_yield, low, maturity, type).price - market_price;
    double f_high = bs_price_and_greeks(spot, strike, rate, div_yield, high, maturity, type).price - market_price;
    if (f_low * f_high > 0.0) return NAN;

    double sigma = 0.25;
    for (int32_t i = 0; i < max_iter; i++) {
        BsResult res = bs_price_and_greeks(spot, strike, rate, div_yield, sigma, maturity, type);
        double diff = res.price - market_price;
        if (fabs(diff) < tol) return sigma;

        if (diff > 0.0) {
            high = sigma;
        } else {
            low = sigma;
        }

        double next_sigma = (res.vega > 1e-10) ? (sigma - diff / res.vega) : 0.5 * (low + high);
        if (next_sigma <= low || next_sigma >= high || isnan(next_sigma)) {
            next_sigma = 0.5 * (low + high);
        }
        sigma = next_sigma;
    }
    return 0.5 * (low + high);
}
