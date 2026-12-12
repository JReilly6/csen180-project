/* entropy.h - Shannon entropy of a byte source. */
#ifndef ENTROPY_H
#define ENTROPY_H

#include <stddef.h>
#include <stdint.h>

/* Fill cnt[256] with byte frequencies of buf[0..n). */
void byte_histogram(const uint8_t *buf, size_t n, uint64_t cnt[256]);

/* Order-0 Shannon entropy in bits/symbol: H = -sum p*log2(p). */
double shannon_entropy(const uint64_t cnt[256], uint64_t n);

#endif