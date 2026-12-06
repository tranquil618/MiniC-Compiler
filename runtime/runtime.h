#ifndef MINIC_RUNTIME_H
#define MINIC_RUNTIME_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

int32_t minic_read(void);
void minic_write(int32_t value);
void minic_division_error(void);

#ifdef __cplusplus
}
#endif

#endif
