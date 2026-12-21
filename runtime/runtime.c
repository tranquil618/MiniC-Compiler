#include "runtime.h"

#include <ctype.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

static void fail(const char *message) {
    fprintf(stderr, "MiniC runtime error: %s\n", message);
    exit(EXIT_FAILURE);
}

int32_t minic_read(void) {
    int ch;
    do {
        ch = getchar();
    } while (isspace(ch));

    if (ch == EOF) fail("expected an integer");
    const int negative = ch == '-';
    if (negative || ch == '+') ch = getchar();
    if (!isdigit(ch)) fail("invalid integer");

    // 考虑整数下界
    const int64_t limit = negative ? -(int64_t)INT32_MIN : INT32_MAX;
    int64_t value = 0;
    while (isdigit(ch)) {
        value = value * 10 + (ch - '0');
        if (value > limit) fail("integer out of range");
        ch = getchar();
    }
    if (ferror(stdin)) fail("cannot read input");
    // 12abc 也算非法输入
    if (ch != EOF && !isspace(ch)) fail("invalid integer");
    return (int32_t)(negative ? -value : value);
}

void minic_write(int32_t value) {
    if (printf("%" PRId32 "\n", value) < 0 || fflush(stdout) == EOF)
        fail("cannot write output");
}

void minic_division_error(void) {
    fail("division by zero or integer overflow");
}
