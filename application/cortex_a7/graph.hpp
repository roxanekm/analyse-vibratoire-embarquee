#pragma once
#include <complex>
#include <cmath>
#include "packet.hpp"

inline void graphs(Packet &p, const int16_t raw[4096][6]) {
    constexpr int N = 4096;
    constexpr double tau = 6.283185307179586;
    using Z = std::complex<double>;
    static Z tw[N / 2], v[N];
    static double hann[N];
    static bool ready = false;
    if (!ready) {
        for (int n = 0; n < N / 2; n++)
            tw[n] = std::polar(1., -tau * n / N);
        for (int n = 0; n < N; n++)
            hann[n] = .5 * (1 - std::cos(tau * n / (N - 1)));
        ready = true;
    }
    for (int a = 0; a < 6; a++) {
        double mean = 0;
        for (int n = 0; n < N; n++)
            mean += raw[n][a];
        mean /= N;
        for (int n = 0; n < N; n++) {
            v[n] = (raw[n][a] - mean) * hann[n] / 2048.;
            p.signal[a][n] = raw[n][a] / 2048.f;
        }
        for (int n = 1, j = 0; n < N; n++) {
            int bit = N / 2;
            while (j & bit) {
                j ^= bit;
                bit >>= 1;
            }
            j ^= bit;
            if (n < j)
                std::swap(v[n], v[j]);
        }
        for (int len = 2; len <= N; len *= 2)
            for (int base = 0; base < N; base += len)
                for (int k = 0; k < len / 2; k++) {
                    Z u = v[base + k], q = v[base + k + len / 2] * tw[k * (N / len)];
                    v[base + k] = u + q;
                    v[base + k + len / 2] = u - q;
                }
        for (int k = 1; k <= N / 2; k++)
            p.spectrum[a][k] = std::norm(v[k]) * (k == N / 2 ? 1 : 2);
    }
}
