#ifndef AV_FREQUENTIEL_H
#define AV_FREQUENTIEL_H

#include <stdint.h>

#define FFT_SIZE 4096
#define FFT_BINS 2049
#define NB_AXES 6

int av_spectre(const int16_t x[FFT_SIZE][NB_AXES], unsigned axe, float spectre[FFT_BINS]);

int av_frequentiel(const int16_t x[4096][6], float out[6][6]);
#endif
