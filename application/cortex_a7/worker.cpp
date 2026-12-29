#include "graph.hpp"
#include <thread>
#include "port.hpp"
#include "model.hpp"
#include "refs.hpp"
#include "journal.hpp"
#include "control.hpp"
#include <cstring>
#include <iomanip>
static_assert(sizeof(float) == 4 && sizeof(double) == 8);
#if __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "Cible little-endian requise"
#endif
using Frame = array<uint8_t, 420>;
#include "tcp.hpp"
void check(bool ok, const char *why) {
    if (!ok)
        throw runtime_error(why);
}
uint32_t crc32(const uint8_t *p, size_t n) {
    uint32_t c = ~0u;
    while (n--) {
        c ^= *p++;
        for (int j = 0; j < 8; j++)
            c = (c >> 1) ^ ((c & 1) ? 0xedb88320u : 0);
    }
    return ~c;
}
void verify(const char *path, size_t size, uint32_t expected_crc) {
    ifstream f(path, ios::binary | ios::ate);
    if (!f || f.tellg() != streamoff(size))
        throw runtime_error(string("Fichier absent ou taille incorrecte : ") + path);
    f.seekg(0);
    vector<uint8_t> v(size);
    readn(f, v.data(), size);
    if (crc32(v.data(), size) != expected_crc)
        throw runtime_error(string("CRC incorrect : ") + path);
}
double ms(Clock::time_point a, Clock::time_point b) {
    return chrono::duration<double, milli>(b - a).count();
}
int replay(int argc, char **argv, bool simulate) {
    bool transport = false;
    int w = 0, b = 0;
    try {
        check(argc <= 2, "Usage : ./diagnostic_arm [tty ou --check]");
        bool dry = argc == 2 && string(argv[1]) == "--check";
        verify("svm.bin", 1272 + 608 * nsv, model_crc);
        verify("ref.bin", 43200, ref_crc);
        Model model("svm");
        check(model.svm && model.rows == 21570 && model.start[5] == nsv && model.gamma == 1. / 72,
              "SVM incompatible");
        ifstream src("ref.bin", ios::binary);
        if (dry) {
            for (w = 0; w < 75; w++) {

                double ref[D];
                readn(src, ref, D);
                check(unsigned(model.predict(ref)) == expected[w % 75], "Écart modèle Python/C++");
            }
            cerr << "Précontrôle PC | 75/75 décisions conformes sur les références Python" << endl;
            return 0;
        }
        Journal log;
        transport = true;
        Echo port(argc == 2 ? argv[1] : "/dev/ttyRPMSG0");
        transport = false;
        uint32_t id = uint32_t(Clock::now().time_since_epoch().count()) | 1u;
        uint32_t wireWindow = 0;
        int valid = 0, rejected = 0, interrupted = 0, errors = 0, disagree = 0, checked = 0,
            slow = 0;
        double maxAI = 0, maxPath = 0, maxDSP = 0;
        for (w = 0; w < totalFrames; w++) {
            if (w && w % 75 == 0) {
                src.clear();
                src.seekg(0);
                check(bool(src), "Relecture références");
            }
            log.command(w + 1, false);
            if (w == 24 && simulate) {
                auto tick = micros();
                log.add(-1, "interruption", "test_reprise", 0, tick, micros());
                cerr << "TEST : interruption logicielle après 24 fenêtres" << endl;
                return 75;
            }
            if (w && w % 15 == 0) {
                id += 2;
                wireWindow = 0;
            }
            static int16_t raw[4096][6];
            static Frame in[128];
            Packet p{};
            p.seq = w + 1;
            snprintf(p.folder, sizeof p.folder, "%s", log.dir.c_str());
            double ref[D], x[D];
            int64_t stamp = micros(), startWindow = stamp, prevBlock = stamp, maxGap = 0;
            int blocks = 0;
            const char *reason = nullptr;
            try {
                readn(src, ref, D);
                Frame reply{};
                Clock::time_point last;
                for (b = 0; b < 128; b++) {
                    auto &f = in[b];
                    if (readFrame(f, w, b) && !reason)
                        reason = "delai_TCP";
                    if (b == 127) {
                        stamp = micros();
                        last = Clock::now();
                    }
                    if (reason)
                        continue;
                    uint32_t crc;
                    memcpy(&crc, f.data() + 416, 4);
                    if (crc != crc32(f.data(), 416)) {
                        reason = "CRC_source";
                        continue;
                    }
                    uint8_t head[32] = {'A',
                                        'V',
                                        1,
                                        1,
                                        uint8_t(1 + (w % 75) / 15),
                                        0,
                                        0,
                                        0,
                                        uint8_t(w % 15),
                                        0,
                                        0,
                                        0,
                                        uint8_t(b),
                                        0,
                                        128,
                                        0,
                                        0,
                                        50,
                                        0,
                                        0,
                                        6,
                                        1,
                                        32,
                                        0,
                                        0,
                                        8,
                                        128,
                                        1,
                                        0,
                                        0,
                                        0,
                                        0};
                    if (memcmp(f.data(), head, 32)) {
                        reason = "entete_sequence";
                        continue;
                    }
                    const int64_t tick = micros();
                    maxGap = max(maxGap, tick - prevBlock);
                    prevBlock = tick;
                    cout.write(reinterpret_cast<const char *>(&tick), sizeof tick).flush();
                    check(bool(cout), "Canal de progression IHM fermé");
                    memcpy(raw[b * 32], f.data() + 32, 384);
                    memcpy(f.data() + 4, &id, 4);
                    memcpy(f.data() + 8, &wireWindow, 4);
                    crc = crc32(f.data(), 416);
                    memcpy(f.data() + 416, &crc, 4);
                    ++blocks;
                    transport = true;
                    reply = port.exchange(f);
                    transport = false;
                    if (b < 127 && reply != f)
                        reason = "echo_RPMsg";
                }
                if (!reason) {
                    {
                        auto &f = in[127];
                        f[3] = 0x4D;
                        auto crc = crc32(reply.data(), 416);
                        if (memcmp(&crc, reply.data() + 416, 4))
                            reason = "CRC_M4";
                        else if (memcmp(f.data(), reply.data(), 28))
                            reason = "sequence_M4";
                        else if (reply[28])
                            reason = "axe_invalide";
                    }
                    uint32_t t[4];
                    memcpy(t, reply.data() + 320, sizeof t);
                    if (!reason && (!t[0] || !t[1] || !t[2] || uint64_t(t[1]) + t[2] != t[3]))
                        reason = "DWT";
                    for (int j = 0; !reason && j < D; j++) {
                        float value;
                        memcpy(&value, reply.data() + 32 + 4 * j, 4);
                        if (!isfinite(value))
                            reason = "valeur_non_finie";
                        x[j] = value;
                        p.values[j / 12][j % 12] = value;
                    }
                    if (!reason) {
                        auto begin = Clock::now();
                        int prediction = model.predict(x);
                        auto end = Clock::now();
                        p.label = prediction;
                        p.dsp = 1000. * t[3] / t[0];
                        p.ai = ms(begin, end);
                        p.path = ms(last, end);
                        for (int j = 0; j < D; j++) {
                            double tol = j % 12 == 6 ? 0. : 1e-5 + 1e-3 * abs(ref[j]);
                            errors += abs(x[j] - ref[j]) > tol;
                        }
                        ++checked;
                        disagree += p.label != expected[w % 75];
                        slow += p.dsp > 60 || p.ai > 40;
                        maxDSP = max(maxDSP, double(p.dsp));
                        maxAI = max(maxAI, double(p.ai));
                        maxPath = max(maxPath, double(p.path));
                        graphs(p, raw);
                    }
                }
            } catch (...) {
                auto now = micros();
                log.add(w, "interruption", transport ? "RPMsg" : "TCP_ou_reference", blocks, now,
                        micros());
                throw;
            }
            if (reason) {
                p.label = REJECTED;
                stamp = micros();
                id += 2;
                wireWindow = 0;
            } else
                ++wireWindow;
            p.checked = checked;
            p.errors = errors;
            p.disagreements = disagree;
            time_t now = time(nullptr);
            tm local{};
            localtime_r(&now, &local);
            strftime(p.hour, sizeof p.hour, "%H:%M:%S", &local);
            Command ack{};
            try {
                int64_t endTicks = 0;
                cout.write(reinterpret_cast<const char *>(&endTicks), sizeof endTicks);
                cout.write(reinterpret_cast<const char *>(&p), sizeof p).flush();
                check(bool(cout), "Canal IHM fermé");
                ack = log.command(w + 1, true);
            } catch (...) {
                log.add(w, "interruption", "IHM", blocks, stamp, micros());
                throw;
            }
            auto elapsed = micros() - startWindow;
            if (elapsed >= 800000 || ack.kind == 'X' || ack.kind == 'T' || w == 34)
                cerr << "Fenêtre " << w + 1 << " | durée demande-traitement " << elapsed / 1000.
                     << " ms | attente max bloc " << maxGap / 1000. << " ms | retour écran "
                     << char(ack.kind) << endl;
            if (reason) {
                ++rejected;
                log.add(w, "rejet", reason, blocks, stamp, micros());
                cerr << "Rejet " << w + 1 << " : " << reason << endl;
            } else if (ack.kind == 'X' || ack.kind == 'T') {
                ++interrupted;
                log.add(w, "interruption", ack.kind == 'T' ? "delai_signal" : "pause", blocks,
                        stamp, micros());
            } else {
                ++valid;
                log.add(w, "decision", "", blocks, stamp, ack.us, &p,
                        ack.kind == 'A' ? "supervision" : "autre");
            }
        }
        char extra;
        check(recv(client, &extra, 1, 0) == 0, "Flux prolongé ou fin TCP absente");
        cerr << "TCP terminé : " << 128LL * totalFrames << " trames | " << 53760LL * totalFrames
             << " octets" << endl;
        cerr << "Fenêtres : " << totalFrames << " | décisions : " << valid
             << " | rejets : " << rejected << " | interruptions : " << interrupted
             << "\nIndicateurs conformes : " << 72 * checked - errors << "/" << 72 * checked
             << "\nDécisions conformes à Python : " << checked - disagree << "/" << checked << fixed
             << setprecision(3) << "\nMax DSP : " << maxDSP << " ms | Max IA : " << maxAI
             << " ms | Max dernier bloc → décision : " << maxPath << " ms" << endl;
        return errors || disagree || slow || rejected || interrupted ? 1 : 0;
    } catch (const exception &e) {
        cerr << "Arrêt fenêtre " << w + 1 << ", bloc " << b << " : " << e.what() << endl;
        return transport ? 75 : 2;
    }
}