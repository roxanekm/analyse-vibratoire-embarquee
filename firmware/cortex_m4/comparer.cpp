#include "port.hpp"
#include <fstream>
#include <cstring>
#include <cmath>
#include <cstdio>
using Frame = std::array<uint8_t, 420>;
static uint32_t crc(const Frame &f) {
    uint32_t c = ~0u;
    for (int i = 0; i < 416; i++) {
        c ^= f[i];
        for (int j = 0; j < 8; j++)
            c = (c >> 1) ^ ((c & 1) ? 0xedb88320u : 0);
    }
    return ~c;
}
static void check(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
int main(int argc, char **argv) {
    int w = 0, b = 0;
    try {
        check(argc == 2 || argc == 3, "usage : ./comparer essai.bin [tty]");
        std::ifstream src(argv[1], std::ios::binary | std::ios::ate);
        check(src && src.tellg() == 18 * (128 * 420 + 72 * 8), "essai.bin absent ou incomplet");
        src.seekg(0);
        Echo port(argc == 3 ? argv[2] : "/dev/ttyRPMSG0");

        double worst = 0;
        double detail_sum[5] = {};
        double detail_max[5] = {};

        double somme_ms[3] = {};
        double max_ms[3] = {};
        int depassements = 0;

        int errors = 0, all = 0;
        uint32_t id = uint32_t(std::chrono::steady_clock::now().time_since_epoch().count()) | 1u;
        for (w = 0; w < 18; w++) {
            if (w == 3)
                id ^= 0x80000000u;
            Frame f{}, reply{};
            for (b = 0; b < 128; b++) {
                check(bool(src.read((char *)f.data(), 420)), "capture tronquée");
                uint32_t c = crc(f);
                check(!memcmp(f.data() + 416, &c, 4), "CRC source");
                memcpy(f.data() + 4, &id, 4);
                c = crc(f);
                memcpy(f.data() + 416, &c, 4);
                reply = port.exchange(f);
                if (b < 127)
                    check(reply == f, "écho différent");
            }
            f[3] = 0x4D;
            uint32_t c = crc(reply);
            check(!memcmp(&c, reply.data() + 416, 4), "CRC résultat");
            check(!memcmp(f.data(), reply.data(), 28), "réponse DSP inattendue");
            check(reply[28] == 0, "axe invalide signalé par le M4");

            uint32_t m[4];
            memcpy(m, reply.data() + 320, sizeof(m));

            check(m[0] > 0 && m[1] > 0 && m[2] > 0, "Compteur DWT invalide");

            check(uint64_t(m[1]) + m[2] == m[3], "Cycles incoherents");

            double ms[3];

            for (int i = 0; i < 3; i++) {
                ms[i] = 1000.0 * m[i + 1] / m[0];
                somme_ms[i] += ms[i];
                if (ms[i] > max_ms[i])
                    max_ms[i] = ms[i];
            }

            if (ms[2] > 60.0)
                depassements++;

            if (w == 0)
                printf("Frequence M4 : %u Hz\n", m[0]);

            printf("Fenetre %02d | Temporel %.3f ms | FFT et bandes %.3f ms | Total %.3f ms\n",
                   w + 1, ms[0], ms[1], ms[2]);

            uint32_t detail[5];
            memcpy(detail, reply.data() + 336, sizeof(detail));

            uint64_t cumul = 0;

            for (int i = 0; i < 5; i++) {
                check(detail[i] > 0, "Mesure detaillee invalide");
                cumul += detail[i];

                double d = 1000.0 * detail[i] / m[0];
                detail_sum[i] += d;

                if (d > detail_max[i])
                    detail_max[i] = d;
            }

            check(cumul <= m[2], "Profilage incoherent");

            uint32_t piles[4];
            memcpy(piles, reply.data() + 356, sizeof(piles));

            const char *taches[] = {"Reception", "Validation", "Assemblage", "DSP"};

            uint32_t capacite[] = {1536, 1024, 1024, 3072};

            if (w == 17) {
                printf("\n--- PILES FREERTOS ---\n");

                for (int i = 0; i < 4; i++) {
                    check(piles[i] <= capacite[i], "Mesure pile incoherente");

                    printf("%s | Allouee %u | Min libre %u | %.2f %% libres\n", taches[i],
                           capacite[i], piles[i], 100.0 * piles[i] / capacite[i]);
                }
            }

            double ref[72];

            check(bool(src.read((char *)ref, sizeof ref)), "référence absente");
            for (int j = 0; j < 72; j++) {
                float value;
                memcpy(&value, reply.data() + 32 + 4 * j, 4);
                double ratio = std::abs(value - ref[j]) / (1e-5 + 1e-3 * std::abs(ref[j]));
                if (j % 12 == 6 ? value != ref[j] : !(ratio <= 1)) {
                    if (errors++ < 4)
                        printf("Écart fenêtre %d axe %d indicateur %d : M4 %.9g Python %.9g\n", w,
                               j / 12 + 1, j % 12 + 1, value, ref[j]);
                }
                if (ratio > worst)
                    worst = ratio;
            }
            if (w == 2 || w == 17) {
                int n = w == 2 ? 216 : 1080;
                printf("%s | %d/%d conformes | écart maximal en %% de la tolérance %.5f %%\n",
                       w == 2 ? "Rampe" : "MAFAULDA", n - errors, n, worst * 100);
                all += errors;
                errors = 0;
                worst = 0;
            }
        }
        printf("Bilan | %d/1296 conformes\n", 1296 - all);

        const char *noms[] = {"Temporel", "Frequentiel", "Total DSP"};

        printf("\n--- PERFORMANCES DSP ---\n");

        for (int i = 0; i < 3; i++)
            printf("%s | Moyenne %.3f ms | Maximum %.3f ms\n", noms[i], somme_ms[i] / 18,
                   max_ms[i]);

        printf("Depassements de 60 ms : %d/18\n", depassements);

        const char *etapes[] = {"Moyenne", "Centrage + Hann", "FFT", "Puissances",
                                "Bandes et dominante"};

        printf("\n--- PROFILAGE FREQUENTIEL ---\n");

        for (int i = 0; i < 5; i++) {
            printf("%s | Moyenne %.3f ms | Maximum %.3f ms | %.2f %%\n", etapes[i],
                   detail_sum[i] / 18, detail_max[i], 100.0 * detail_sum[i] / somme_ms[1]);
        }

        return all ? 1 : 0;

    } catch (const std::exception &e) {
        fprintf(stderr, "Arrêt fenêtre %d bloc %d : %s\n", w, b < 128 ? b : 127, e.what());
        return 2;
    }
}
