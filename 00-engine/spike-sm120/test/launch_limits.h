#ifndef SM120_TEST_LAUNCH_LIMITS_H
#define SM120_TEST_LAUNCH_LIMITS_H

#include <stddef.h>
#include <stdint.h>

// Constraints for the single-block test launches, not the production engine.
typedef struct {
    uint64_t address;
    size_t bytes;
} TestBuffer;

static inline int fits(TestBuffer b, size_t count, size_t width) {
    return b.address && count && width && count <= b.bytes / width;
}

static inline int q8_valid(unsigned m, unsigned k, TestBuffer w, TestBuffer x,
                           TestBuffer scale, TestBuffer out) {
    // One thread per row. The signed 32-bit accumulator must fit even
    // when every product is (-128) * (-128).
    return m <= 256 && k <= INT32_MAX / 16384 &&
           fits(w, m, k) && fits(x, k, 1) &&
           fits(scale, m, sizeof(float)) && fits(out, m, sizeof(float));
}

static inline int softmax_valid(unsigned n, TestBuffer x, TestBuffer y) {
    // The PTX reads x[0] before testing the loop bound.
    return fits(x, n, sizeof(float)) && fits(y, n, sizeof(float));
}
#endif
