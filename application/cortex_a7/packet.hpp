#pragma once
#include "longueur.hpp"
#include <stdint.h>
struct Packet {
    uint32_t seq, label, errors, disagreements;
    uint32_t reason, checked;
    char hour[12], folder[48];
    float dsp, ai, path, values[6][12], signal[6][4096], spectrum[6][2049];
};
static_assert(sizeof(Packet) == 96 + 4 * 6 * (12 + 4096 + 2049));
struct Command {
    int64_t us;
    uint32_t seq, kind;
};
constexpr unsigned REJECTED = 5;
