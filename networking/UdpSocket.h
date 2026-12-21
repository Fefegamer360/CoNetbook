#pragma once

#include <cstdint>
#include <string>

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  using SocketHandle = SOCKET;
  static constexpr SocketHandle INVALID_SOCK = INVALID_SOCKET;
#else
  #include <arpa/inet.h>
  #include <netinet/in.h>
  #include <sys/socket.h>
  using SocketHandle = int;
  static constexpr SocketHandle INVALID_SOCK = -1;
#endif

namespace conetbook {
namespace net {

struct Endpoint {
    sockaddr_in addr{};
    bool valid = false;

    std::string toString() const;
    bool equals(const Endpoint& other) const;
};

class UdpSocket {
public:
    UdpSocket();
    ~UdpSocket();

    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;

    bool open(uint16_t bindPort = 0, const std::string& bindAddr = "0.0.0.0");
    void close();
    bool isOpen() const { return sock_ != INVALID_SOCK; }

    uint16_t localPort() const;
    bool setNonBlocking(bool nonBlocking);
    bool setBufferSizes(int recvBytes, int sendBytes);

    int sendTo(const void* data, size_t len, const Endpoint& dst);
    int recvFrom(void* data, size_t maxLen, Endpoint& srcOut);

    static Endpoint makeEndpoint(const std::string& ip, uint16_t port);
    static bool initNetwork();
    static void shutdownNetwork();

private:
    SocketHandle sock_ = INVALID_SOCK;
};

} // namespace net
} // namespace conetbook
