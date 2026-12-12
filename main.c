/* main.c - benchmark: how close do Huffman and arithmetic coding get to the
 * Shannon entropy, and what does it cost in time?
 *
 *   ./entropy_bench                 synthetic source suite
 *   ./entropy_bench --sweep         binary source, P(0)=p swept 0.5 .. 0.999
 *   ./entropy_bench FILE [FILE...]  real files (order-0 byte model)
 *   options: --n N (symbols per synthetic source), --reps R (timing runs),
 *            --csv (machine-readable output)
 * Exit status is non-zero if any round trip fails.
 */
#define _POSIX_C_SOURCE 200809L
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "codec.h"
#include "entropy.h"

/* ------------------------------------------------------------ utilities */
static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}

static uint64_t rng_state = 0x9E3779B97F4A7C15ULL;
static uint64_t rng_next(void) {          /* xorshift64* */
    rng_state ^= rng_state >> 12;
    rng_state ^= rng_state << 25;
    rng_state ^= rng_state >> 27;
    return rng_state * 0x2545F4914F6CDD1DULL;
}
static double rng_unit(void) { return (rng_next() >> 11) * (1.0 / 9007199254740992.0); }

/* Draw n symbols (values 0..k-1) with probabilities proportional to w[]. */
static uint8_t *gen_source(const double *w, int k, size_t n) {
    double cum[256], tot = 0;
    for (int i = 0; i < k; i++) { tot += w[i]; cum[i] = tot; }
    uint8_t *buf = malloc(n ? n : 1);
    if (!buf) return NULL;
    for (size_t i = 0; i < n; i++) {
        double u = rng_unit() * tot;
        int lo = 0, hi = k - 1;
        while (lo < hi) { int m = (lo + hi) / 2; if (cum[m] > u) hi = m; else lo = m + 1; }
        buf[i] = (uint8_t)lo;
    }
    return buf;
}

/* ------------------------------------------------------------ measurement */
typedef struct {
    double H;                 /* order-0 empirical entropy, bits/symbol     */
    double huff_bps, arith_bps;        /* payload bits per symbol           */
    double huff_total, arith_total;    /* bytes incl. header                */
    double huff_enc, huff_dec, ar_enc, ar_dec;   /* best-of-reps, ms        */
    int ok;
} Result;

static int measure(const uint8_t *data, size_t n, int reps, Result *r) {
    uint64_t cnt[256];
    byte_histogram(data, n, cnt);
    r->H = shannon_entropy(cnt, n);
    r->ok = 1;

    uint8_t *back = malloc(n ? n : 1);
    if (!back) return -1;
    double best[4] = {1e300, 1e300, 1e300, 1e300};
    for (int c = 0; c < 2; c++) {
        Encoded (*enc)(const uint8_t *, size_t) = c ? arith_encode : huff_encode;
        int (*dec)(const uint8_t *, size_t, size_t, uint8_t *) = c ? arith_decode : huff_decode;
        Encoded e = {0};
        for (int k = 0; k < reps; k++) {
            if (e.data) free(e.data);
            double t0 = now_ms();
            e = enc(data, n);
            double t1 = now_ms();
            if (t1 - t0 < best[2 * c]) best[2 * c] = t1 - t0;
        }
        if (n && !e.data) { free(back); return -1; }
        for (int k = 0; k < reps; k++) {
            memset(back, 0, n);
            double t0 = now_ms();
            int rc = dec(e.data, e.size, n, back);
            double t1 = now_ms();
            if (t1-t0 < best[2*c+1]) best[2*c+1] = t1-t0;
            if (rc || memcmp(data, back, n)) r->ok = 0;
        }
        double bps = n ? (double)e.payload_bits/n : 0;
        if (c) { r->arith_bps = bps; r->arith_total = e.size; }
        else { r->huff_bps = bps; r->huff_total = e.size; }
        free(e.data);
    }
    free(back);
    r->huff_enc = best[0]; r->huff_dec = best[1];
    r->ar_enc = best[2]; r->ar_dec = best[3];
    return r->ok ? 0 : -1;
}

static int report(const char *name, const uint8_t *data, size_t n, int reps, int csv) {
    Result r = {0};
    int rc = measure(data, n, reps, &r);
    if (csv) {
        putchar('"');
        for (const char *p = name; *p; p++) { if (*p == '"') putchar('"'); putchar(*p); }
        printf("\",%zu,%.8f,%.8f,%.8f,%.0f,%.0f,%.6f,%.6f,%.6f,%.6f,%d\n",
            n,r.H,r.huff_bps,r.arith_bps,r.huff_total,r.arith_total,
            r.huff_enc,r.huff_dec,r.ar_enc,r.ar_dec,rc == 0);
    } else {
        printf("%s (%zu bytes): H=%.6f bits/symbol\n",name,n,r.H);
        printf("  Huffman: %.6f bps, %.0f bytes, encode %.3f ms, decode %.3f ms\n",r.huff_bps,r.huff_total,r.huff_enc,r.huff_dec);
        printf("  Arithmetic: %.6f bps, %.0f bytes, encode %.3f ms, decode %.3f ms\n",r.arith_bps,r.arith_total,r.ar_enc,r.ar_dec);
        printf("  Round trip: %s\n",rc ? "FAIL" : "OK");
    }
    return rc != 0;
}

static int synthetic(const char *name, const double *w, int k, size_t n, int reps, int csv) {
    uint8_t *data = gen_source(w,k,n);
    if (!data) return 1;
    int rc = report(name,data,n,reps,csv);
    free(data); return rc;
}

static int file_test(const char *name, int reps, int csv) {
    FILE *fp = fopen(name,"rb");
    if (!fp) { perror(name); return 1; }
    if (fseek(fp,0,SEEK_END)) { fclose(fp); return 1; }
    long end = ftell(fp);
    if (end < 0 || fseek(fp,0,SEEK_SET)) { fclose(fp); return 1; }
    size_t n = (size_t)end;
    uint8_t *data = malloc(n ? n : 1);
    if (!data || fread(data,1,n,fp) != n) { free(data); fclose(fp); return 1; }
    fclose(fp);
    int rc = report(name,data,n,reps,csv);
    free(data); return rc;
}

int main(int argc, char **argv) {
    size_t n = 1000000;
    int reps = 3, csv = 0, sweep = 0, fail = 0;
    const char **files = calloc((size_t)argc,sizeof(*files));
    if (!files) return 1;
    int nf = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i],"--csv")) csv = 1;
        else if (!strcmp(argv[i],"--sweep")) sweep = 1;
        else if (!strcmp(argv[i],"--n") || !strcmp(argv[i],"--reps")) {
            int is_n = !strcmp(argv[i],"--n");
            if (++i == argc) goto usage;
            char *end;
            unsigned long long v = strtoull(argv[i],&end,10);
            if (!*argv[i] || *end || argv[i][0]=='-' || !v || v > (is_n ? SIZE_MAX/65536u : 10000u)) goto usage;
            if (is_n) n = (size_t)v; else reps = (int)v;
        } else if (argv[i][0]=='-') goto usage;
        else files[nf++] = argv[i];
    }
    if (csv) puts("dataset,n,entropy,huff_bps,arith_bps,huff_bytes,arith_bytes,huff_enc_ms,huff_dec_ms,arith_enc_ms,arith_dec_ms,ok");
    if (nf) {
        for (int i=0;i<nf;i++) fail |= file_test(files[i],reps,csv);
    } else if (sweep) {
        double ps[] = {.5,.6,.7,.8,.9,.95,.99,.999};
        for (size_t i=0;i<sizeof(ps)/sizeof(*ps);i++) {
            double w[]={ps[i],1-ps[i]}; char name[40];
            snprintf(name,sizeof(name),"binary_p=%.3f",ps[i]);
            fail |= synthetic(name,w,2,n,reps,csv);
        }
    } else {
        double w[256]; for(int i=0;i<256;i++) w[i]=1;
        int ks[]={1,2,4,16,256};
        for(size_t i=0;i<sizeof(ks)/sizeof(*ks);i++) {
            char name[40]; snprintf(name,sizeof(name),"uniform_%d",ks[i]);
            fail |= synthetic(name,w,ks[i],n,reps,csv);
        }
        double skew[]={.9,.1}, four[]={.7,.1,.1,.1};
        fail |= synthetic("binary_90_10",skew,2,n,reps,csv);
        fail |= synthetic("skewed_four",four,4,n,reps,csv);
    }
    free(files); return fail;
usage:
    fprintf(stderr,"Usage: %s [--n N] [--reps R] [--csv] [--sweep | FILE ...]\n",argv[0]);
    free(files); return 1;
}
