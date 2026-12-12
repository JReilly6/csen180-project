/* arith.c - static arithmetic coder (Witten-Neal-Cleary, integer version).
 *
 * 32-bit code interval, frequencies scaled to a total of 2^16, so every
 * symbol gets a fractional-bit share of the output instead of Huffman's
 * whole-bit share. Bit-oriented output with "pending bit" underflow
 * handling (no carry propagation problems).
 *
 * Complexity: counting O(n); encoding O(n) with two 64-bit multiplies and
 * divides per symbol plus renormalisation; decoding adds a binary search
 * (log2 256 = 8 steps) per symbol.
 *
 * Header layout: [k-1][sym, (freq-1) lo, hi] * k   (1 + 3k bytes).
 */
#include <string.h>

#include "bitio.h"
#include "codec.h"
#include "entropy.h"

#define PRECISION   32
#define TOP         0xFFFFFFFFULL
#define HALF        0x80000000ULL
#define QUARTER     0x40000000ULL
#define THREE_Q     0xC0000000ULL
#define MODEL_TOTAL 65536u

/* Scale counts to frequencies summing exactly to MODEL_TOTAL, each >= 1. */
static void build_model(const uint64_t cnt[256], uint64_t n, uint32_t f[256]) {
    uint64_t sum = 0;
    int big = 0;
    for (int s = 0; s < 256; s++) {
        f[s] = 0;
        if (!cnt[s]) continue;
        uint64_t v = cnt[s] * MODEL_TOTAL / n;
        f[s] = v ? (uint32_t)v : 1;
        sum += f[s];
        if (cnt[s] > cnt[big]) big = s;
    }
    while (sum < MODEL_TOTAL) { f[big]++; sum++; }
    while (sum > MODEL_TOTAL) {
        int m = big;
        for (int s = 0; s < 256; s++) if (f[s] > f[m]) m = s;
        f[m]--; sum--;
    }
}

Encoded arith_encode(const uint8_t *in, size_t n) {
    Encoded e = {0};
    if (n == 0) return e;

    uint64_t cnt[256];
    uint32_t f[256];
    uint32_t cum[257];
    byte_histogram(in, n, cnt);
    build_model(cnt, n, f);
    cum[0] = 0;
    for (int s = 0; s < 256; s++) cum[s + 1] = cum[s] + f[s];

    BitWriter bw;
    bw_init(&bw, n / 2 + 1024);
    int nsym = 0;
    for (int s = 0; s < 256; s++) if (f[s]) nsym++;
    bw_put_code(&bw, (uint64_t)(nsym - 1), 8);
    for (int s = 0; s < 256; s++)
        if (f[s]) {
            bw_put_code(&bw, (uint64_t)s, 8);
            bw_put_code(&bw, (f[s] - 1) & 0xFF, 8);
            bw_put_code(&bw, (f[s] - 1) >> 8, 8);
        }
    e.header_bytes = bw.len;
    size_t hdr_bits = bw.bits;

    uint64_t low = 0, high = TOP;
    uint64_t pending = 0;
    for (size_t i = 0; i < n; i++) {
        int s = in[i];
        uint64_t range = high - low + 1;
        high = low + range * cum[s + 1] / MODEL_TOTAL - 1;
        low  = low + range * cum[s]     / MODEL_TOTAL;
        for (;;) {
            if (high < HALF) {
                bw_put(&bw, 0);
                for (; pending; pending--) bw_put(&bw, 1);
            } else if (low >= HALF) {
                bw_put(&bw, 1);
                for (; pending; pending--) bw_put(&bw, 0);
                low -= HALF; high -= HALF;
            } else if (low >= QUARTER && high < THREE_Q) {
                pending++;
                low -= QUARTER; high -= QUARTER;
            } else break;
            low <<= 1;
            high = (high << 1) | 1;
        }
    }
    pending++;
    int bit = low >= QUARTER;
    bw_put(&bw, bit);
    while (pending--) bw_put(&bw, !bit);
    e.payload_bits = bw.bits - hdr_bits;
    bw_flush(&bw);
    e.data = bw.buf; e.size = bw.len;
    return e;
}

int arith_decode(const uint8_t *comp, size_t clen, size_t n, uint8_t *out) {
    if (!n) return clen ? -1 : 0;
    if (!comp || !clen) return -1;
    unsigned k = (unsigned)comp[0] + 1;
    size_t hdr = 1 + 3*k;
    if (clen <= hdr) return -1;
    uint32_t f[256] = {0}, cum[257] = {0};
    for (unsigned i = 0; i < k; i++) {
        unsigned s = comp[1+3*i];
        if (f[s]) return -1;
        f[s] = 1u + comp[2+3*i] + ((uint32_t)comp[3+3*i] << 8);
    }
    for (int s = 0; s < 256; s++) cum[s+1] = cum[s] + f[s];
    if (cum[256] != MODEL_TOTAL) return -1;
    BitReader br; br_init(&br, comp, clen, hdr);
    uint64_t low = 0, high = TOP, value = 0;
    for (int i = 0; i < PRECISION; i++) value = (value << 1) | br_get(&br);
    for (size_t i = 0; i < n; i++) {
        if (value < low || value > high) return -1;
        uint64_t range = high-low+1;
        uint64_t target = ((value-low+1)*MODEL_TOTAL-1)/range;
        int a = 0, b = 256;
        while (a+1 < b) {
            int m = (a+b)/2;
            if (cum[m] <= target) a = m; else b = m;
        }
        out[i] = (uint8_t)a;
        high = low + range*cum[a+1]/MODEL_TOTAL-1;
        low = low + range*cum[a]/MODEL_TOTAL;
        for (;;) {
            if (high < HALF) { /* no offset */ }
            else if (low >= HALF) { low -= HALF; high -= HALF; value -= HALF; }
            else if (low >= QUARTER && high < THREE_Q) {
                low -= QUARTER; high -= QUARTER; value -= QUARTER;
            } else break;
            low <<= 1; high = (high << 1) | 1;
            value = (value << 1) | br_get(&br);
        }
    }
    return 0;
}
