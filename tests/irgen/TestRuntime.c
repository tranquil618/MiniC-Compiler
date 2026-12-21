#include "runtime.h"

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

// 仅用于测试生成程序与公共 ABI 的交互，测试输入每行提供一个整数。
int32_t minic_read(void) {
    char line[128];
    if (fgets(line, sizeof line, stdin) == NULL) {
        fputs("test runtime: missing input\n", stderr);
        exit(1);
    }

    char* end;
    errno = 0;
    const long value = strtol(line, &end, 10);
    if (end == line || errno == ERANGE || value < INT32_MIN || value > INT32_MAX) {
        fputs("test runtime: invalid integer\n", stderr);
        exit(1);
    }
    while (isspace((unsigned char)*end)) {
        ++end;
    }
    if (*end != '\0') {
        fputs("test runtime: invalid integer\n", stderr);
        exit(1);
    }
    return (int32_t)value;
}

void minic_write(int32_t value) {
    printf("%" PRId32 "\n", value);
}

void minic_division_error(void) {
    fputs("test runtime: division error\n", stderr);
    exit(2);
}
