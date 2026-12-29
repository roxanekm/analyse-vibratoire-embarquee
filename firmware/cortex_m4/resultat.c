#include "stm32mp1xx.h"
#include "resultat.h"
#include "temporel.h"
#include "frequentiel.h"
#include <string.h>
extern uint32_t cycles_dsp[5];
extern void av_mesure_piles(uint32_t *piles);

void av_resultat(const AvState *s, uint8_t *f) {
    _Static_assert(sizeof(float) == 4, "float32");

    float temporel[6][6];
    float frequentiel[6][6];

    const int16_t (*x)[6] = s->samples[s->bank ^ 1u];

    uint32_t t0 = DWT->CYCCNT;
    int status = av_temporel(x, temporel);
    uint32_t t1 = DWT->CYCCNT;

    if (!status)
        status = av_frequentiel(x, frequentiel);
    uint32_t t2 = DWT->CYCCNT;

    f[3] = 0x4D;
    f[28] = (uint8_t)status;

    memset(f + 32, 0, 384);

    if (!status) {
        for (unsigned axe = 0; axe < 6; axe++) {

            memcpy(f + 32 + axe * 48, temporel[axe], 24);

            memcpy(f + 32 + axe * 48 + 24, frequentiel[axe], 24);
        }
    }

    uint32_t mesures[4] = {SystemCoreClock, t1 - t0, t2 - t1, t2 - t0};
    memcpy(f + 320, mesures, sizeof(mesures));
    memcpy(f + 336, cycles_dsp, sizeof(cycles_dsp));

    uint32_t piles[4];
    av_mesure_piles(piles);
    memcpy(f + 356, piles, sizeof(piles));

    uint32_t crc = 0xffffffffu;

    for (unsigned i = 0; i < 416; i++) {
        crc ^= f[i];

        for (unsigned j = 0; j < 8; j++)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
    }

    crc = ~crc;
    memcpy(f + 416, &crc, 4);
}
