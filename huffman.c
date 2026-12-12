/* huffman.c - static canonical Huffman coding (order-0, per-symbol).
 *
 * Complexity: counting O(n); tree construction O(k log k) for k distinct
 * symbols (binary heap); encoding O(n) table lookups; bitwise canonical
 * decoding O(n * average code length).
 *
 * Header layout: [k-1][sym,len] * k   (1 + 2k bytes).
 * Codes are canonical, so the lengths alone reconstruct the code.
 */
#include <stdio.h>
#include <string.h>

#include "bitio.h"
#include "codec.h"
#include "entropy.h"

#define MAX_LEN 56

typedef struct {
    uint64_t freq;
    int left, right;   /* -1 for leaves */
} Node;

/* ---- min-heap of node indices, ordered by (freq, index) ---- */
typedef struct { int a[512]; int n; } Heap;

static int less(const Node *nd, int x, int y) {
    if (nd[x].freq != nd[y].freq) return nd[x].freq < nd[y].freq;
    return x < y;
}

static void heap_push(Heap *h, const Node *nd, int v) {
    int i = h->n++;
    h->a[i] = v;
    while (i > 0) {
        int p = (i - 1) / 2;
        if (!less(nd, h->a[i], h->a[p])) break;
        int t = h->a[i]; h->a[i] = h->a[p]; h->a[p] = t;
        i = p;
    }
}

static int heap_pop(Heap *h, const Node *nd) {
    int top = h->a[0];
    h->a[0] = h->a[--h->n];
    int i = 0;
    for (;;) {
        int l = 2 * i + 1, r = l + 1, m = i;
        if (l < h->n && less(nd, h->a[l], h->a[m])) m = l;
        if (r < h->n && less(nd, h->a[r], h->a[m])) m = r;
        if (m == i) break;
        int t = h->a[i]; h->a[i] = h->a[m]; h->a[m] = t;
        i = m;
    }
    return top;
}

/* Compute code lengths from frequencies. Returns max length (0 if empty). */
static int huff_lengths(const uint64_t cnt[256], uint8_t len[256]) {
    Node nd[512];
    Heap h = {.n = 0};
    int nn = 0, nsym = 0, only = -1;
    memset(len, 0, 256);
    for (int s = 0; s < 256; s++) {
        if (!cnt[s]) continue;
        nd[s].freq = cnt[s]; nd[s].left = nd[s].right = -1;
        nsym++; only = s;
    }
    if (nsym == 0) return 0;
    if (nsym == 1) { len[only] = 1; return 1; }   /* 1 bit is the minimum */

    nn = 256;
    for (int s = 0; s < 256; s++) if (cnt[s]) heap_push(&h, nd, s);
    while (h.n > 1) {
        int a = heap_pop(&h, nd), b = heap_pop(&h, nd);
        nd[nn].freq = nd[a].freq + nd[b].freq;
        nd[nn].left = a; nd[nn].right = b;
        heap_push(&h, nd, nn++);
    }
    int root = heap_pop(&h, nd);

    int stack[512], depth[512], sp = 0, maxlen = 0;
    stack[sp] = root; depth[sp++] = 0;
    while (sp) {
        sp--;
        int v = stack[sp], d = depth[sp];
        if (nd[v].left < 0) {
            len[v] = (uint8_t)d;
            if (d > maxlen) maxlen = d;
        } else {
            stack[sp] = nd[v].left;  depth[sp++] = d + 1;
            stack[sp] = nd[v].right; depth[sp++] = d + 1;
        }
    }
    return maxlen;
}

/* Assign canonical codes in increasing length, then symbol order. */
static int canonical(const uint8_t len[256], uint64_t code[256]) {
    uint64_t next = 0;
    for (int l = 1; l <= MAX_LEN; l++) {
        next <<= 1;
        for (int s = 0; s < 256; s++) if (len[s] == l) {
            if (next >= (1ULL << l)) return -1;
            code[s] = next++;
        }
    }
    return 0;
}

Encoded huff_encode(const uint8_t *in, size_t n) {
    Encoded e = {0};
    if (n == 0) return e;

    uint64_t cnt[256];
    uint8_t len[256];
    uint64_t code[256] = {0};
    byte_histogram(in, n, cnt);
    if (huff_lengths(cnt, len) > MAX_LEN || canonical(len, code)) return e;
    BitWriter bw;
    bw_init(&bw, n / 2 + 1024);
    int k = 0;
    for (int s = 0; s < 256; s++) if (len[s]) k++;
    bw_put_code(&bw, k - 1, 8);
    for (int s = 0; s < 256; s++) if (len[s]) {
        bw_put_code(&bw, s, 8);
        bw_put_code(&bw, len[s], 8);
    }
    e.header_bytes = bw.len;
    size_t start = bw.bits;
    for (size_t i = 0; i < n; i++) bw_put_code(&bw, code[in[i]], len[in[i]]);
    e.payload_bits = bw.bits - start;
    bw_flush(&bw);
    e.data = bw.buf; e.size = bw.len;
    return e;
}

int huff_decode(const uint8_t *comp, size_t clen, size_t n, uint8_t *out) {
    if (!n) return clen ? -1 : 0;
    if (!comp || !clen) return -1;
    unsigned k = (unsigned)comp[0] + 1;
    size_t hdr = 1 + 2 * k;
    if (clen < hdr) return -1;
    uint8_t len[256] = {0};
    uint64_t code[256] = {0}, first[MAX_LEN+1] = {0};
    unsigned count[MAX_LEN+1] = {0}, offset[MAX_LEN+1] = {0};
    uint8_t symbols[256];
    for (unsigned i = 0; i < k; i++) {
        unsigned s = comp[1+2*i], l = comp[2+2*i];
        if (!l || l > MAX_LEN || len[s]) return -1;
        len[s] = l;
    }
    if (canonical(len, code)) return -1;
    unsigned j = 0;
    for (int l = 1; l <= MAX_LEN; l++) {
        offset[l] = j;
        for (int s = 0; s < 256; s++) if (len[s] == l) {
            if (!count[l]) first[l] = code[s];
            count[l]++; symbols[j++] = (uint8_t)s;
        }
    }
    BitReader br; br_init(&br, comp, clen, hdr);
    for (size_t i = 0; i < n; i++) {
        uint64_t v = 0;
        int found = 0;
        for (int l = 1; l <= MAX_LEN; l++) {
            if (br.pos >= br.nbits) return -1;
            v = (v << 1) | (unsigned)br_get(&br);
            if (count[l] && v >= first[l] && v-first[l] < count[l]) {
                out[i] = symbols[offset[l] + (unsigned)(v-first[l])];
                found = 1; break;
            }
        }
        if (!found) return -1;
    }
    return 0;
}
