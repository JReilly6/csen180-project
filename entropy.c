#include "entropy.h"

#include <math.h>
#include <string.h>

void byte_histogram(const uint8_t *buf, size_t n, uint64_t cnt[256]) {
    memset(cnt, 0, 256 * sizeof(uint64_t));
    for (size_t i = 0; i < n; i++) cnt[buf[i]]++;
}

double shannon_entropy(const uint64_t cnt[256], uint64_t n) {
    if (n == 0) return 0.0;
    double h = 0.0;
    for (int i = 0; i < 256; i++) {
        if (cnt[i] == 0) continue;
        double p = (double)cnt[i] / (double)n;
        h -= p * log2(p);
    }
    return h;
}