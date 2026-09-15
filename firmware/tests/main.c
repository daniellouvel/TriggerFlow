#include "test_util.h"
#include <stdio.h>

void test_linear_sequence(TestResult *r);
void test_parallel_branches(TestResult *r);

int main(void) {
    TestResult r = {0, 0};

    test_linear_sequence(&r);
    test_parallel_branches(&r);

    printf("\n%d passed, %d failed\n", r.passed, r.failed);
    return r.failed == 0 ? 0 : 1;
}
