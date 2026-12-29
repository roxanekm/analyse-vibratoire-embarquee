#pragma once
#include <arpa/inet.h>
#include <sys/socket.h>
#include <poll.h>
#include <unistd.h>
#include <stdexcept>
#include <cerrno>
#include <cstdio>
static int client = -1;
static int acceptPC(const char *ip, const char *port) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    int n = std::stoi(port);
    if (n < 1 || n > 65535 || inet_pton(AF_INET, ip, &a.sin_addr) != 1 || !a.sin_addr.s_addr)
        throw std::runtime_error("Adresse locale ou port incorrect");
    a.sin_port = htons(n);
    int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0), one = 1;
    if (fd < 0 || setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one) ||
        bind(fd, (sockaddr *)&a, sizeof a) || listen(fd, 1)) {
        perror("TCP");
        return -1;
    }
    fprintf(stderr, "En écoute sur %s:%d (120 s)\n", ip, n);
    pollfd p{fd, POLLIN, 0};
    int c = poll(&p, 1, 120000) > 0 ? accept(fd, nullptr, nullptr) : -1;
    close(fd);
    if (c < 0)
        return -1;
    timeval timeout{12, 0};
    if (setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout))
        return -1;
    return c;
}
static bool readFrame(Frame &f, int w, int b) {
    size_t i = 0;
    auto start = micros();
    bool stale = false;
    while (i < f.size()) {
        int64_t elapsed = micros() - start;
        if (!stale && elapsed >= 1000000) {
            fprintf(stderr,
                    "Attente TCP > 1 s | fenêtre %d bloc %d | %zu/420 octets. Fenêtre invalidée.\n",
                    w + 1, b, i);
            stale = true;
        }
        auto left = (stale ? 12000000 : 1000000) - elapsed;
        if (left <= 0)
            throw std::runtime_error("Délai TCP de 12 s dépassé, " + std::to_string(i) +
                                     "/420 octets");
        pollfd p{client, POLLIN, 0};
        int r = poll(&p, 1, int((left + 999) / 1000));
        if (!r || (r < 0 && errno == EINTR))
            continue;
        if (r < 0)
            throw std::system_error(errno, std::generic_category(), "poll TCP");
        auto n = recv(client, f.data() + i, f.size() - i, MSG_DONTWAIT);
        if (n < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK))
            continue;
        if (!n)
            throw std::runtime_error("PC déconnecté, trame tronquée " + std::to_string(i) +
                                     "/420 octets");
        if (n < 0) {
            int e = errno;
            throw std::system_error(e, std::generic_category(),
                                    "recv TCP errno=" + std::to_string(e));
        }
        i += n;
    }
    auto delay = micros() - start;
    if (delay >= 250000)
        fprintf(stderr, "Réception TCP fenêtre %d bloc %d après %.1f ms\n", w + 1, b,
                delay / 1000.);
    return stale || delay >= 1000000;
}
