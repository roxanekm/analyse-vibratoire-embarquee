#include "longueur.hpp"
#include <arpa/inet.h>
#include <netinet/tcp.h>
#include <unistd.h>
#include <chrono>
#include <thread>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <array>
#include <algorithm>
#include <cerrno>

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
int main(int argc, char **argv) try {
    if (argc != 4)
        throw std::runtime_error("Usage: replay fichier.av IPv4 port");
    std::ifstream input(argv[1], std::ios::binary | std::ios::ate);
    auto size = static_cast<std::streamoff>(input.tellg());
    if (size != 4032000)
        throw std::runtime_error("Capture absente, vide ou tronquée");
    input.seekg(0);
    sockaddr_in peer{};
    int port = std::stoi(argv[3]);
    if (port < 1 || port > 65535 || inet_pton(AF_INET, argv[2], &peer.sin_addr) != 1)
        throw std::runtime_error("Adresse ou port invalide");
    peer.sin_family = AF_INET;
    peer.sin_port = htons(port);
    int fd = socket(AF_INET, SOCK_STREAM, 0), one = 1;
    timeval timeout{15, 0};
    if (fd < 0 || setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one) ||
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof timeout) ||
        connect(fd, reinterpret_cast<sockaddr *>(&peer), sizeof peer)) {
        perror("TCP");
        return 1;
    }
    std::array<char, 1260> frame{};
    auto start = Clock::now();
    auto deadline = start;
    Clock::duration worst{};
    int late = 0;
    constexpr long long n = 128LL * totalFrames;
    for (long long i = 0; i < n; i += 3) {
        if (i && i % 9600 == 0) {
            input.clear();
            input.seekg(0);
        }
        size_t count = std::min<std::streamoff>(3, n - i);
        size_t bytes = count * 420;
        if (!input.read(frame.data(), bytes))
            throw std::runtime_error("Lecture incomplète");
        deadline += 2500us * count;
        std::this_thread::sleep_until(deadline);
        for (size_t offset = 0; offset < bytes;) {
            auto n = send(fd, frame.data() + offset, bytes - offset, MSG_NOSIGNAL);
            if (n < 0 && errno == EINTR)
                continue;
            if (n <= 0) {
                perror("Envoi TCP");
                std::cerr << "Trames précédentes : " << i << std::endl;
                return 1;
            }
            offset += n;
        }
        auto delay = Clock::now() - deadline;
        worst = std::max(worst, delay);
        if (delay >= 2500us)
            ++late;
    }
    shutdown(fd, SHUT_WR);
    close(fd);
    std::cout << n << " trames envoyées en "
              << std::chrono::duration<double>(Clock::now() - start).count() << " s | retard max "
              << std::chrono::duration<double, std::milli>(worst).count()
              << " ms | groupes en retard >= 2,5 ms : " << late << std::endl;
} catch (const std::exception &e) {
    std::cerr << e.what() << std::endl;
    return 1;
}
