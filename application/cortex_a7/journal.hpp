#pragma once
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include <time.h>
#include <cerrno>
#include <stdexcept>
#include <cstdio>
#include <string>
#include <poll.h>
static int64_t micros() {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return int64_t(t.tv_sec) * 1000000 + t.tv_nsec / 1000;
}
struct Journal {
    std::string dir;
    FILE *f = nullptr;
    int rows = 0, seg = 0;
    bool paused = false;
    Journal() {
        if (mkdir("logs", 0750) && errno != EEXIST)
            throw std::runtime_error("logs inaccessible");
        char pattern[] = "logs/session-XXXXXX";
        if (!mkdtemp(pattern))
            throw std::runtime_error("Création du journal impossible");
        dir = pattern;
        std::cerr << "Journal : " << dir << std::endl;
        rotate();
    }
    void rotate() {
        if (f) {
            auto old = f;
            f = nullptr;
            if (fclose(old))
                throw std::runtime_error("Fermeture CSV");
        }
        auto path = dir + "/part-" + std::to_string(++seg) + ".csv";
        f = fopen(path.c_str(), "wx");
        if (!f ||
            fputs("session;fenetre;source;index_source;statut;motif;classe;blocs;debut_us;fin_us;"
                  "modele;crc_modele;vue;rms_R1_csv;heure;dsp_ms;ia_ms\n",
                  f) < 0 ||
            fflush(f))
            throw std::runtime_error("Journal indisponible");
        rows = 0;
    }
    ~Journal() {
        if (f)
            fclose(f);
    }
    void add(int i, const char *status, const char *why, int blocks, int64_t t, int64_t end,
             const Packet *p = nullptr, const char *view = "") {
        if (rows >= 5000)
            rotate();
        char key[64] = ";;", values[128] = ";;;";
        if (i >= 0)
            snprintf(key, sizeof key, "%d;%d;%d", i + 1, (i % 75) / 15 + 1, i % 15);
        const char *names[] = {"horizontal-misalignment", "imbalance", "normal", "underhang",
                               "vertical-misalignment"};
        if (p)
            snprintf(values, sizeof values, "%.8g;%s;%.3f;%.3f", p->values[1][0], p->hour, p->dsp,
                     p->ai);
        if (fprintf(f, "%s;%s;%s;%s;%s;%d;%lld;%lld;final_v1;%08x;%s;%s\n", dir.c_str() + 5, key,
                    status, why, p ? names[p->label] : "", blocks, (long long)t, (long long)end,
                    model_crc, view, values) < 0 ||
            fflush(f))
            throw std::runtime_error("Écriture du journal impossible");
        ++rows;
    }
    Command command(int seq, bool ack) {
        for (;;) {
            pollfd pf{1, POLLIN, 0};
            int n = poll(&pf, 1, paused && !ack ? -1 : 10000);
            if (n < 0 && errno == EINTR)
                continue;
            if (n <= 0)
                throw std::runtime_error("Délai de réponse IHM");
            Command cmd{};
            if (recv(1, &cmd, sizeof cmd, MSG_WAITALL) != sizeof cmd)
                throw std::runtime_error("IHM fermée");
            if (cmd.kind == 'P' || cmd.kind == 'R') {
                paused = cmd.kind == 'P';
                add(-1, paused ? "pause" : "reprise", "", 0, cmd.us, micros());
                continue;
            }
            if (cmd.seq != unsigned(seq) || (!ack && (cmd.kind != 'N' || paused)) ||
                (ack && cmd.kind != 'A' && cmd.kind != 'H' && cmd.kind != 'X' && cmd.kind != 'T'))
                throw std::runtime_error("Commande hors séquence");
            return cmd;
        }
    }
};
