#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    char name[512];
    int kind, level, slot;
    bool charging, estimated, cable;
} CTReading;
// Positive = number of results, zero = no matching interface, negative = error.
int ctRead(uint32_t service, int vid, int pid, int page, int usage, int iface, CTReading *rows);
bool ctProfile(int vid, int pid, CTReading *row);
int ctTests(void);
#ifdef __cplusplus
}
#endif
