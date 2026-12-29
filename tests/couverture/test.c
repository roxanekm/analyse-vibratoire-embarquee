#include "temporel.h"
#include "frequentiel.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
static int16_t x[4096][6];
static float y[6][6], ref[6][6], p[2049];
int main(void) {
    for (int i = 0; i < 4096; i++)
        for (int a = 0; a < 6; a++)
            x[i][a] = i % 2 ? 2048 : -2048;
    assert(!av_temporel(x, y));
    for (int a = 0; a < 6; a++) {
        float expected[] = {1, 1, -2, 0, 1, 2};
        for (int j = 0; j < 6; j++)
            assert(y[a][j] == expected[j]);
    }
    memcpy(ref, y, sizeof y);
    for (int i = 0; i < 4096; i++)
        x[i][5] = 711;
    assert(av_temporel(x, y) == 6 && !memcmp(ref, y, sizeof y));
    puts("Temporel OK : six indicateurs par axe et rejet d'un axe constant");
    assert(av_spectre(NULL, 0, p) == -1 && av_spectre(x, 0, NULL) == -1);
    assert(av_spectre(x, 6, p) == -1 && av_spectre(x, 5, p) == -2);
    assert(av_frequentiel(NULL, y) == -1 && av_frequentiel(x, NULL) == -1);
    assert(av_frequentiel(x, y) == 6 && !memcmp(ref, y, sizeof y));
    assert(!av_spectre(x, 0, p) && p[0] == 0 && p[2048] > p[2047]);
    const int bins[] = {16, 80, 320, 640, 1280, 1600};
    for (int i = 0; i < 4096; i++)
        for (int a = 0; a < 6; a++)
            x[i][a] = (int16_t)lrint(16000 * sin(2 * acos(-1.) * i * bins[a] / 4096));
    assert(!av_frequentiel(x, y));
    for (int a = 0; a < 6; a++) {
        assert(y[a][0] == bins[a] * 3.125f);
        double s = 0;
        for (int j = 1; j <= 5; j++) {
            assert(y[a][j] >= 0 && y[a][j] < 1.0001);
            s += y[a][j];
        }
        assert(fabs(s - 1) < 0.0001 && y[a][a < 5 ? a + 1 : 5] > .99);
    }
    puts("Fréquentiel OK : entrées invalides, Nyquist, six pics, cinq bandes et normalisation");
}
