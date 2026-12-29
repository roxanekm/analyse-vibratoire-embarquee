#pragma once
#include <stdint.h>
#include <math.h>
#include <stdlib.h>
typedef float float32_t;
typedef struct {
    int Sint;
    unsigned fftLenRFFT;
    float *pTwiddleRFFT;
} arm_rfft_fast_instance_f32;
static const int arm_cfft_sR_f32_len2048 = 2048;
static float twiddleCoef_rfft_4096[1];
static struct {
    volatile uint32_t CYCCNT;
} compteur_pc;
#define DWT (&compteur_pc)
static void arm_rfft_fast_f32(arm_rfft_fast_instance_f32 *f, float *x, float *out, int inverse) {
    unsigned n = f->fftLenRFFT;
    if (n != 4096 || inverse)
        abort();
    double re[4096], im[4096] = {0};
    for (unsigned i = 0, j = 0; i < n; i++) {
        re[j] = x[i];
        unsigned b = n >> 1;
        while (b && (j & b)) {
            j ^= b;
            b >>= 1;
        }
        j ^= b;
    }
    for (unsigned m = 2; m <= n; m *= 2)
        for (unsigned j = 0; j < m / 2; j++) {
            double a = -2 * acos(-1.) * j / m, c = cos(a), s = sin(a);
            for (unsigned k = j; k < n; k += m) {
                unsigned l = k + m / 2;
                double u = c * re[l] - s * im[l], v = s * re[l] + c * im[l];
                re[l] = re[k] - u;
                im[l] = im[k] - v;
                re[k] += u;
                im[k] += v;
            }
        }
    out[0] = re[0];
    out[1] = re[n / 2];
    for (unsigned k = 1; k < n / 2; k++) {
        out[2 * k] = re[k];
        out[2 * k + 1] = im[k];
    }
}
