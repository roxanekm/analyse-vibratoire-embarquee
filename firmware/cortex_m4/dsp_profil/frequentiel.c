#include "hann_lut.h"
#include "stm32mp1xx.h"
#include "frequentiel.h"
#include "arm_math.h"
#include "arm_const_structs.h"
#include "arm_common_tables.h"
#include <math.h>

uint32_t cycles_dsp[5];

static inline uint32_t chrono(void) {
    __asm volatile("" ::: "memory");
    uint32_t t = DWT->CYCCNT;
    __asm volatile("" ::: "memory");
    return t;
}

static float entree[FFT_SIZE];
static float sortie[FFT_SIZE];

int av_spectre(const int16_t x[FFT_SIZE][NB_AXES], unsigned axe, float spectre[FFT_BINS]) {
    if (!x || !spectre || axe >= NB_AXES)
        return -1;

    arm_rfft_fast_instance_f32 fft;

    fft.Sint = arm_cfft_sR_f32_len2048;
    fft.fftLenRFFT = FFT_SIZE;
    fft.pTwiddleRFFT = (float32_t *)twiddleCoef_rfft_4096;

    uint32_t t0 = chrono();
    int32_t somme = 0;

    for (unsigned i = 0; i < FFT_SIZE; i++)
        somme += x[i][axe];

    float moyenne = (float)somme / FFT_SIZE;

    uint32_t t1 = chrono();
    for (unsigned i = 0; i < FFT_SIZE; i++) {
        float signal = (x[i][axe] - moyenne) / 2048.0f;

        unsigned idx = (i < FFT_SIZE / 2) ? i : FFT_SIZE - 1 - i;

        float hann = hann_lut[idx];

        entree[i] = signal * hann;
    }

    uint32_t t2 = chrono();
    arm_rfft_fast_f32(&fft, entree, sortie, 0);

    uint32_t t3 = chrono();
    spectre[0] = 0.0f;

    //Le spectre unilatéral regroupe les puissances des fréquences opposées
    float total = 0.0f;

    for (unsigned k = 1; k < FFT_SIZE / 2; k++) {
        float re = sortie[2 * k];
        float im = sortie[2 * k + 1];

        spectre[k] = 2.0f * (re * re + im * im);
        total += spectre[k];
    }

    //Nyquist est unique et doit pas être doublé
    spectre[FFT_SIZE / 2] = sortie[1] * sortie[1];
    total += spectre[FFT_SIZE / 2];

    if (!isfinite(total) || total <= 0.0f)

        return -2;

    uint32_t t4 = chrono();

    cycles_dsp[0] += t1 - t0;
    cycles_dsp[1] += t2 - t1;
    cycles_dsp[2] += t3 - t2;
    cycles_dsp[3] += t4 - t3;

    return 0;
}

#include <string.h>

int av_frequentiel(const int16_t x[4096][6], float out[6][6]) {
    if (!x || !out)
        return -1;

    memset(cycles_dsp, 0, sizeof(cycles_dsp));

    float resultat[6][6] = {0};

    for (unsigned axe = 0; axe < 6; axe++) {

        int status = av_spectre(x, axe, entree);

        if (status != 0)
            return axe + 1;

        float total = 0.0f;

        uint32_t debut = chrono();
        float maximum = 0.0f;
        unsigned dominant = 0;

        for (unsigned k = 1; k < FFT_BINS; k++) {

            float puissance = entree[k];
            float frequence = k * 3.125f;

            total += puissance;

            if (puissance > maximum) {
                maximum = puissance;
                dominant = k;
            }

            unsigned bande;

            if (frequence < 100.0f)
                bande = 1;
            else if (frequence < 500.0f)
                bande = 2;
            else if (frequence < 1500.0f)
                bande = 3;
            else if (frequence < 3000.0f)
                bande = 4;
            else
                bande = 5;

            resultat[axe][bande] += puissance;
        }

        resultat[axe][0] = dominant * 3.125f;

        for (unsigned b = 1; b <= 5; b++)

            resultat[axe][b] /= total;

        cycles_dsp[4] += chrono() - debut;
    }

    memcpy(out, resultat, sizeof(resultat));

    return 0;
}
