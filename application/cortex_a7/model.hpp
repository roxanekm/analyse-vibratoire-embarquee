#pragma once
#include <ctime>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <sys/resource.h>
#include <vector>
using namespace std;
using Clock = chrono::steady_clock;
using Vec = vector<double>;
constexpr int D = 72, K = 5;
static_assert(sizeof(double) == 8);
template <class T> void readn(ifstream &f, T *p, size_t n) {
    if (!f.read(reinterpret_cast<char *>(p), sizeof(T) * n))
        throw runtime_error("Lecture incomplète");
}
struct Model {
    bool svm;
    uint32_t rows, start[K + 1]{};
    double mean[D], scale[D], bias[10], gamma{};
    Vec weights, support, kernels;
    explicit Model(const string &name) {
        ifstream f(name + ".bin", ios::binary);
        uint32_t h[3];
        readn(f, h, 3);
        if (h[0] != 701 || h[1] > 1 || !h[2] || h[2] > 1000000)
            throw runtime_error("Format invalide");
        svm = h[1];
        rows = h[2];
        readn(f, mean, D);
        readn(f, scale, D);
        readn(f, bias, svm ? 10 : 5);
        if (svm) {
            readn(f, &gamma, 1);
            for (int i = 0; i < K; i++) {
                uint32_t n;
                readn(f, &n, 1);
                if (n > rows - start[i])
                    throw runtime_error("Supports invalides");
                start[i + 1] = start[i] + n;
            }
            kernels.resize(start[K]);
            support.resize(D * kernels.size());
            readn(f, support.data(), support.size());
        }
        weights.resize(svm ? (K - 1) * kernels.size() : K * D);
        readn(f, weights.data(), weights.size());
    }
    int predict(const double *x) {
        double z[D];
        for (int d = 0; d < D; d++)
            z[d] = (x[d] - mean[d]) / scale[d];
        double score[K]{};
        if (!svm) {
            for (int i = 0; i < K; i++) {
                score[i] = bias[i];
                for (int d = 0; d < D; d++)
                    score[i] += weights[i * D + d] * z[d];
            }
        } else {
            const size_t n = kernels.size();
            for (size_t s = 0; s < n; s++) {
                double dist = 0;
                for (int d = 0; d < D; d++) {
                    double a = z[d] - support[s * D + d];
                    dist += a * a;
                }
                kernels[s] = exp(-gamma * dist);
            }
            // Vote un contre un, ordre des coefficients de libsvm.
            int pair = 0;
            for (int i = 0; i < K; i++)
                for (int j = i + 1; j < K; j++) {
                    double v = bias[pair++];
                    for (auto s = start[i]; s < start[i + 1]; s++)
                        v += weights[(j - 1) * n + s] * kernels[s];
                    for (auto s = start[j]; s < start[j + 1]; s++)
                        v += weights[i * n + s] * kernels[s];
                    score[v > 0 ? i : j]++;
                }
        }
        return int(max_element(score, score + K) - score);
    }
};
