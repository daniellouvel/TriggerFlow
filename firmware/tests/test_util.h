#ifndef TF_TEST_UTIL_H
#define TF_TEST_UTIL_H

#include <stdio.h>

typedef struct { int passed; int failed; } TestResult;

#define TF_CHECK(r, cond) do { \
    if (cond) { (r)->passed++; } \
    else { (r)->failed++; printf("  FAIL: %s (line %d)\n", #cond, __LINE__); } \
} while (0)

#endif /* TF_TEST_UTIL_H */
