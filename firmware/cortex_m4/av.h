#ifndef AV_H
#define AV_H
#include <stdint.h>
#include <stddef.h>
enum { AV_SIZE = 420, AV_BLOCKS = 128, AV_BYTES = 384 };
typedef struct {
    uint32_t session, window, completed;
    unsigned next, bank;
    int16_t samples[2][4096][6];
} AvState;
int av_valid(const uint8_t *p, size_t size);
int av_append(AvState *s, uint8_t *p);
#endif
