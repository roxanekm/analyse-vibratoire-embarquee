#include "av.h"
#include <string.h>
#if __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "Cible little-endian requise"
#endif
static uint32_t get32(const uint8_t *p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
int av_valid(const uint8_t *p, size_t size) {
    static const uint8_t profile[18] = {128, 0, 0, 50, 0, 0, 6, 1, 32, 0, 0, 8, 128, 1, 0, 0, 0, 0};
    if (size != AV_SIZE || memcmp(p, "AV\1\1", 4) || !get32(p + 4) || p[12] >= 128 || p[13] ||
        memcmp(p + 14, profile, sizeof profile))
        return 0;
    uint32_t crc = 0xffffffffu;
    for (unsigned i = 0; i < 416; i++) {
        crc ^= p[i];
        for (unsigned j = 0; j < 8; j++)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
    }
    return ~crc == get32(p + 416);
}
int av_append(AvState *s, uint8_t *p) {
    const uint32_t id = get32(p + 4), w = get32(p + 8);
    const unsigned block = p[12];
    if (id != s->session) {
        if (w || block)
            return 0;
        s->session = id;
        s->window = 0;
        s->next = 0;
    } else if (w != s->window || block != s->next)
        return 0;
    uint8_t *dst = (uint8_t *)&s->samples[s->bank] + block * AV_BYTES;
    memcpy(dst, p + 32, AV_BYTES);
    memcpy(p + 32, dst, AV_BYTES);
    if (++s->next == AV_BLOCKS) {
        ++s->completed;
        ++s->window;
        s->next = 0;
        // Le DSP lit le tampon terminé pendant que l’indice désigne le suivant.
        s->bank ^= 1u;
    }
    return 1;
}
