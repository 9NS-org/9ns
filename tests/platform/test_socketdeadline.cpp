#include "core/net/Net.h"

#include <iostream>

int main() {
    sockaddr_storage address{};
    int length = 0;
    parseEndpoint("[::1]:1053", 53, address, length);
    if (address.ss_family != AF_INET6) return 1;
    parseEndpoint("127.0.0.1:1053", 53, address, length);
    std::string error;
    auto peer = openConnected(address, length, SOCK_DGRAM, IPPROTO_UDP, error);
    if (!peer.valid()) {
        std::cerr << error << '\n';
        return 2;
    }
    setReceiveDeadline(peer.get(), NetClock::now() + std::chrono::milliseconds(125));
    timeval timeout{};
    socklen_t size = sizeof(timeout);
    if (getsockopt(peer.get(), SOL_SOCKET, SO_RCVTIMEO, &timeout, &size)) return 3;
    if (timeout.tv_sec || timeout.tv_usec <= 0 || timeout.tv_usec > 250000) return 4;
    std::cout << "POSIX socket deadline OK\n";
}
