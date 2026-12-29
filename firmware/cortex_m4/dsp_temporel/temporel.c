#include "temporel.h"
#include <math.h>
#include <string.h>

//Compile sans -ffast-math
static inline void add(float value, float *s, float *err) {
    float z = value - *err;
    float next = *s + z;
    *err = (next - *s) - z;
    *s = next;
}
int av_temporel(const int16_t x[4096][6], float out[6][6]) {
    float tmp[6][6];
    for (int a = 0; a < 6; a++) {
        int32_t lo = 32767, hi = -32768, sum = 0;
        int64_t ss = 0;
        for (int i = 0; i < 4096; i++) {
            int32_t v = x[i][a];
            if (v < lo)
                lo = v;
            if (v > hi)
                hi = v;
            sum += v;
            ss += v * v;
        }
        if (hi == lo)
            return a + 1;
        int64_t varnum = 4096 * ss - (int64_t)sum * sum;
        float rms = sqrtf((float)ss / 4096.0f);
        float denom = sqrtf((float)varnum);
        float inv = 1.0f / denom;
        float m3 = 0, m4 = 0, c3 = 0, c4 = 0;
        for (int i = 0; i < 4096; i++) {
            float u = (float)(4096 * (int32_t)x[i][a] - sum) * inv;
            float u2 = u * u;
            add(u2 * u, &m3, &c3);
            add(u2 * u2, &m4, &c4);
        }
        tmp[a][0] = rms / 2048.0f;
        tmp[a][1] = denom / (4096.0f * 2048.0f);
        tmp[a][2] = m4 / 4096.0f - 3.0f;
        tmp[a][3] = m3 / 4096.0f;
        tmp[a][4] = (float)(hi > -lo ? hi : -lo) / rms;
        tmp[a][5] = (float)(hi - lo) / 2048.0f;
        for (int j = 0; j < 6; j++)
            if (!isfinite(tmp[a][j]))
                return a + 1;
    }
    memcpy(out, tmp, sizeof tmp);
    return 0;
}
