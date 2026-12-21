#include "runtime.h"
#include <string.h>

int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "division") == 0) {
        minic_division_error();
        return 0;
    }
    minic_write(minic_read());
    if (argc == 2 && strcmp(argv[1], "pair") == 0)
        minic_write(minic_read());
    return 0;
}
