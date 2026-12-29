#pragma once
#include <iostream>
#include <cstdint>
#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>
#include <array>
#include <chrono>
#include <system_error>
#include <stdexcept>
#include <string>
#include <cerrno>

class Echo {
    using Timer = std::chrono::steady_clock;
    int fd;
    termios saved{};
    static void ensure(int rc, const char *operation) {
        if (rc < 0)
            throw std::system_error(errno, std::generic_category(), operation);
    }
    void wait_for(short event, Timer::time_point deadline) {
        for (;;) {
            auto left = deadline - Timer::now();
            if (left <= Timer::duration::zero())
                throw std::runtime_error("délai RPMsg dépassé");
            pollfd p{fd, event, 0};
            int ms = int(std::chrono::ceil<std::chrono::milliseconds>(left).count());
            int n = poll(&p, 1, ms);
            if (n < 0 && errno == EINTR)
                continue;
            ensure(n, "poll RPMsg");
            if (p.revents & (POLLERR | POLLNVAL | POLLHUP))
                throw std::runtime_error("canal RPMsg indisponible");
            if (p.revents & event)
                return;
        }
    }

  public:
    Echo(const Echo &) = delete;
    Echo &operator=(const Echo &) = delete;
    explicit Echo(const char *path) {
        fd = open(path, O_RDWR | O_NONBLOCK | O_NOCTTY | O_CLOEXEC);
        ensure(fd, "ouverture RPMsg");
        try {
            ensure(tcgetattr(fd, &saved), "tcgetattr");
            auto raw = saved;
            cfmakeraw(&raw);
            raw.c_cc[VMIN] = 1;
            raw.c_cc[VTIME] = 0;
            ensure(tcflush(fd, TCIFLUSH), "tcflush");
            ensure(tcsetattr(fd, TCSANOW, &raw), "tcsetattr");
        } catch (...) {
            close(fd);
            throw;
        }
    }
    ~Echo() {
        if (tcsetattr(fd, TCSANOW, &saved) < 0)
            std::cerr << "Attention, restauration du terminal impossible\n";
        close(fd);
    }
    std::array<uint8_t, 420> exchange(const std::array<uint8_t, 420> &frame) {
        auto begin = Timer::now(), deadline = begin + std::chrono::seconds(2);
        for (;;) {
            wait_for(POLLOUT, deadline);
            auto n = write(fd, frame.data(), frame.size());
            if (n < 0 && (errno == EINTR || errno == EAGAIN))
                continue;
            ensure(int(n), "écriture RPMsg");
            if (size_t(n) != frame.size())
                throw std::runtime_error("écriture RPMsg partielle");
            break;
        }
        std::array<uint8_t, 420> reply{};
        size_t pos = 0;
        while (pos < reply.size()) {
            wait_for(POLLIN, deadline);
            auto n = read(fd, reply.data() + pos, reply.size() - pos);
            if (n < 0 && (errno == EINTR || errno == EAGAIN))
                continue;
            ensure(int(n), "lecture RPMsg");
            if (!n)
                throw std::runtime_error("canal RPMsg fermé");
            pos += n;
        }
        auto end = Timer::now();
        if (end > deadline)
            throw std::runtime_error("délai RPMsg dépassé");
        return reply;
    }
};
