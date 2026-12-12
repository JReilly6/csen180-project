/* bitio.h - minimal MSB-first bit writer / reader (header-only). */
#ifndef BITIO_H
#define BITIO_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint8_t *buf;
    size_t cap, len;   /* bytes allocated / bytes completed            */
    size_t bits;       /* total bits written so far (excl. flush pad)  */
    uint32_t acc;      /* partial byte                                 */
    int nacc;          /* bits in partial byte                         */
} BitWriter;

static inline void bw_init(BitWriter *w, size_t cap_hint) {
    w->cap = cap_hint ? cap_hint : 64;
    w->buf = (uint8_t *)malloc(w->cap);
    w->len = 0; w->bits = 0; w->acc = 0; w->nacc = 0;
}

static inline void bw_byte(BitWriter *w, uint8_t b) {
    if (w->len == w->cap) {
        w->cap *= 2;
        w->buf = (uint8_t *)realloc(w->buf, w->cap);
    }
    w->buf[w->len++] = b;
}

static inline void bw_put(BitWriter *w, int bit) {
    w->acc = (w->acc << 1) | (uint32_t)(bit & 1);
    w->bits++;
    if (++w->nacc == 8) {
        bw_byte(w, (uint8_t)w->acc);
        w->acc = 0; w->nacc = 0;
    }
}

/* Write the low `len` bits of `code`, most significant first. */
static inline void bw_put_code(BitWriter *w, uint64_t code, int len) {
    for (int i = len - 1; i >= 0; i--) bw_put(w, (int)((code >> i) & 1));
}

/* Pad the final byte with zeros (padding is NOT counted in w->bits). */
static inline void bw_flush(BitWriter *w) {
    if (w->nacc) {
        bw_byte(w, (uint8_t)(w->acc << (8 - w->nacc)));
        w->acc = 0; w->nacc = 0;
    }
}

typedef struct {
    const uint8_t *buf;
    size_t nbits, pos;
} BitReader;

static inline void br_init(BitReader *r, const uint8_t *buf, size_t nbytes,
                           size_t start_byte) {
    r->buf = buf;
    r->nbits = nbytes * 8;
    r->pos = start_byte * 8;
}

/* Reads past the end return 0 (the arithmetic decoder relies on this). */
static inline int br_get(BitReader *r) {
    if (r->pos >= r->nbits) { r->pos++; return 0; }
    int bit = (r->buf[r->pos >> 3] >> (7 - (r->pos & 7))) & 1;
    r->pos++;
    return bit;
}

#endif