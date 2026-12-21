#include "UdpSocket.h"
#include <cstring>
#include <sstream>

#ifndef _WIN32
  #include <fcntl.h>
  #include <unistd.h>
#endif

namespace conetbook {
namespace net {

std::string Endpoint::toString() const {
    char buf[64] = {};
    inet_ntop(AF_INET, &addr.sin_addr, buf, sizeof(buf));
    std::ostringstream oss;
    oss << buf << ":" << ntohs(addr.sin_port);
    return oss.str();
}

bool Endpoint::equals(const Endpoint& other) const {
    return valid && other.valid &&
           addr.sin_addr.s_addr == other.addr.sin_addr.s_addr &&
           addr.sin_port == other.addr.sin_port;
}

bool UdpSocket::initNetwork() {
#ifdef _WIN32
    WSADATA wsaData;
    return WSAStartup(MAKEWORD(2, 2), &wsaData) == 0;
#else
    return true;
#endif
}

void UdpSocket::shutdownNetwork() {
#ifdef _WIN32
    WSACleanup();
#endif
}

UdpSocket::UdpSocket() = default;

UdpSocket::~UdpSocket() {
    close();
}

bool UdpSocket::open(uint16_t bindPort, const std::string& bindAddr) {
    close();
    sock_ = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock_ == INVALID_SOCK) return false;

    int reuse = 1;
    setsockopt(sock_, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(bindPort);
    if (bindAddr.empty() || bindAddr == "0.0.0.0") {
        addr.sin_addr.s_addr = INADDR_ANY;
    } else {
        inet_pton(AF_INET, bindAddr.c_str(), &addr.sin_addr);
    }

    if (::bind(sock_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        close();
        return false;
    }

    setBufferSizes(2 * 1024 * 1024, 2 * 1024 * 1024);
    setNonBlocking(true);
    return true;
}

void UdpSocket::close() {
    if (sock_ != INVALID_SOCK) {
#ifdef _WIN32
        ::closesocket(sock_);
#else
        ::close(sock_);
#endif
        sock_ = INVALID_SOCK;
    }
}

uint16_t UdpSocket::localPort() const {
    if (sock_ == INVALID_SOCK) return 0;
    sockaddr_in addr{};
#ifdef _WIN32
    int len = sizeof(addr);
#else
    socklen_t len = sizeof(addr);
#endif
    if (::getsockname(sock_, reinterpret_cast<sockaddr*>(&addr), &len) == 0) {
        return ntohs(addr.sin_port);
    }
    return 0;
}

bool UdpSocket::setNonBlocking(bool nonBlocking) {
    if (sock_ == INVALID_SOCK) return false;
#ifdef _WIN32
    u_long mode = nonBlocking ? 1 : 0;
    return ioctlsocket(sock_, FIONBIO, &mode) == 0;
#else
    int flags = fcntl(sock_, F_GETFL, 0);
    if (flags < 0) return false;
    flags = nonBlocking ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK);
    return fcntl(sock_, F_SETFL, flags) == 0;
#endif
}

bool UdpSocket::setBufferSizes(int recvBytes, int sendBytes) {
    if (sock_ == INVALID_SOCK) return false;
    int r1 = setsockopt(sock_, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&recvBytes), sizeof(recvBytes));
    int r2 = setsockopt(sock_, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&sendBytes), sizeof(sendBytes));
    return (r1 == 0 && r2 == 0);
}

int UdpSocket::sendTo(const void* data, size_t len, const Endpoint& dst) {
    if (sock_ == INVALID_SOCK || !dst.valid) return -1;
    return static_cast<int>(::sendto(
        sock_,
        reinterpret_cast<const char*>(data),
        static_cast<int>(len),
        0,
        reinterpret_cast<const sockaddr*>(&dst.addr),
        sizeof(dst.addr)));
}

int UdpSocket::recvFrom(void* data, size_t maxLen, Endpoint& srcOut) {
    if (sock_ == INVALID_SOCK) return -1;
#ifdef _WIN32
    int fromLen = sizeof(srcOut.addr);
#else
    socklen_t fromLen = sizeof(srcOut.addr);
#endif
    int n = static_cast<int>(::recvfrom(
        sock_,
        reinterpret_cast<char*>(data),
        static_cast<int>(maxLen),
        0,
        reinterpret_cast<sockaddr*>(&srcOut.addr),
        &fromLen));
    srcOut.valid = (n >= 0);
    return n;
}

Endpoint UdpSocket::makeEndpoint(const std::string& ip, uint16_t port) {
    Endpoint ep;
    ep.addr.sin_family = AF_INET;
    ep.addr.sin_port = htons(port);
    if (inet_pton(AF_INET, ip.c_str(), &ep.addr.sin_addr) == 1) {
        ep.valid = true;
    }
    return ep;
}

} // namespace net
} // namespace conetbook
