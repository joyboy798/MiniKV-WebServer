#pragma once

#include <netinet/in.h>

#include <cstdint>
#include <string>

namespace net {

/// Thin wrapper around IPv4 sockaddr_in.
class InetAddress {
public:
    explicit InetAddress(uint16_t port = 0, bool loopbackOnly = false);
    InetAddress(const std::string& ip, uint16_t port);
    explicit InetAddress(const struct sockaddr_in& addr) noexcept : addr_(addr) {}

    std::string toIp() const;
    std::string toIpPort() const;
    uint16_t port() const noexcept;

    const struct sockaddr* getSockAddr() const noexcept {
        return reinterpret_cast<const struct sockaddr*>(&addr_);
    }

    socklen_t sockLen() const noexcept {
        return sizeof(addr_);
    }

    void setSockAddrInet(const struct sockaddr_in& addr) noexcept {
        addr_ = addr;
    }

private:
    struct sockaddr_in addr_{};
};

}  // namespace net
