//WSL/Linux, C++17. Une connexion TCP par capture AV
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
    if (size <= 0 || size % 420)
        throw std::runtime_error("Capture absente, vide ou tronquée");
    input.seekg(0);
    sockaddr_in peer{};
    int port = std::stoi(argv[3]);
    if (port < 1 || port > 65535 || inet_pton(AF_INET, argv[2], &peer.sin_addr) != 1)
        throw std::runtime_error("Adresse ou port invalide");
    peer.sin_family = AF_INET;
    peer.sin_port = htons(port);
    int fd = socket(AF_INET, SOCK_STREAM, 0), one = 1;
    timeval timeout{5, 0};
    if (fd < 0 || setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one) ||
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof timeout) ||
        connect(fd, reinterpret_cast<sockaddr *>(&peer), sizeof peer)) {
        perror("TCP");
        return 1;
    }
    std::array<char, 420> frame{};
    auto start = Clock::now();
    auto deadline = start;
    Clock::duration worst{};
    int late = 0;
    for (std::streamoff i = 0; i < size / 420; ++i) {
        if (!input.read(frame.data(), frame.size()))
            throw std::runtime_error("Lecture incomplète");
        deadline += 2500us;
        std::this_thread::sleep_until(deadline);
        for (size_t offset = 0; offset < frame.size();) {
            auto n = send(fd, frame.data() + offset, frame.size() - offset, MSG_NOSIGNAL);
            if (n < 0 && errno == EINTR)
                continue;
            if (n <= 0) {
                perror("Envoi TCP");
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
    std::cout << size / 420 << " trames envoyées en "
              << std::chrono::duration<double>(Clock::now() - start).count() << " s | retard max "
              << std::chrono::duration<double, std::milli>(worst).count()
              << " ms | retards >= 2,5 ms : " << late << std::endl;
} catch (const std::exception &e) {
    std::cerr << e.what() << std::endl;
    return 1;
}
