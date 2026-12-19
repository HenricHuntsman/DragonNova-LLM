// CPU-only tests of the validation used by edge_cases.c. No GPU allocations.
#include "launch_limits.h"
#include <stdio.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); return 1; \
} ++checks; } while (0)

int main(void) {
    int checks = 0;
    TestBuffer w = {1, 64 * 256}, x = {2, 256};
    TestBuffer s = {3, 64 * sizeof(float)}, y = {4, 64 * sizeof(float)};
    TestBuffer empty = {0, SIZE_MAX}, short_y = {4, y.bytes - 1};
    TestBuffer big = {5, SIZE_MAX};

    CHECK(q8_valid(64, 256, w, x, s, y));
    CHECK(q8_valid(256, 1, big, big, big, big));
    CHECK(!q8_valid(257, 1, big, big, big, big));
    CHECK(!q8_valid(0, 256, w, x, s, y));
    CHECK(!q8_valid(64, 0, w, x, s, y));
    CHECK(!q8_valid(1, UINT32_MAX, big, big, big, big));
    CHECK(!q8_valid(64, 256, empty, x, s, y));
    CHECK(!q8_valid(64, 256, w, empty, s, y));
    CHECK(!q8_valid(64, 256, w, x, empty, y));
    CHECK(!q8_valid(64, 256, w, x, s, empty));
    CHECK(!q8_valid(64, 256, w, x, s, short_y));
    CHECK(!q8_valid(64, 256, x, x, s, y));
    CHECK(!q8_valid(64, 256, w, short_y, s, y));
    CHECK(!q8_valid(64, 256, w, x, short_y, y));
    CHECK(!fits(big, SIZE_MAX, 2));
    CHECK(softmax_valid(64, x, y));
    CHECK(!softmax_valid(0, x, y));
    CHECK(!softmax_valid(64, empty, y));
    CHECK(!softmax_valid(64, x, short_y));

    printf("PASS: %d host launch checks\n", checks);
    return 0;
}
