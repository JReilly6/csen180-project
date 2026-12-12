/* codec.h - common interface for the two lossless coders. */
#ifndef CODEC_H
#define CODEC_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint8_t *data;        /* header + payload (malloc'd, caller frees)     */
    size_t size;          /* total bytes                                   */
    size_t header_bytes;  /* model description (code lengths / freqs)      */
    size_t payload_bits;  /* exact coded bits, excluding header and pad    */
} Encoded;

/* Static order-0 canonical Huffman coder. */
Encoded huff_encode(const uint8_t *in, size_t n);
int     huff_decode(const uint8_t *comp, size_t clen, size_t n, uint8_t *out);

/* Static order-0 arithmetic coder (32-bit integer, 16-bit frequencies). */
Encoded arith_encode(const uint8_t *in, size_t n);
int     arith_decode(const uint8_t *comp, size_t clen, size_t n, uint8_t *out);

#endif