#include "net/SocketOps.h"

#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <stdexcept>

#include "net/InetAddress.h"

namespace net::sockets {

void setNonBlocking(int fd) {
    int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags >= 0) {
        ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    }
    int fdFlags = ::fcntl(fd, F_GETFD, 0);
    if (fdFlags >= 0) {
        ::fcntl(fd, F_SETFD, fdFlags | FD_CLOEXEC);
    }
}

int createNonblockingTcpSocket() {
#ifdef __linux__
    int fd = ::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, IPPROTO_TCP);
#else
    int fd = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd >= 0) {
        setNonBlocking(fd);
    }
#endif
    if (fd < 0) {
        throw std::runtime_error("createNonblockingTcpSocket failed: " +
                                 std::string(std::strerror(errno)));
    }
    return fd;
}

void setReuseAddr(int fd, bool on) {
    int opt = on ? 1 : 0;
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
}

void setReusePort(int fd, bool on) {
#ifdef SO_REUSEPORT
    int opt = on ? 1 : 0;
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEPORT, &opt, sizeof(opt));
#else
    (void)fd;
    (void)on;
#endif
}

void setTcpNoDelay(int fd, bool on) {
    int opt = on ? 1 : 0;
    ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &opt, sizeof(opt));
}

void bindOrDie(int fd, const InetAddress& addr) {
    if (::bind(fd, addr.getSockAddr(), addr.sockLen()) < 0) {
        throw std::runtime_error("bind failed on " + addr.toIpPort() + ": " +
                                 std::string(std::strerror(errno)));
    }
}

void listenOrDie(int fd, int backlog) {
    if (::listen(fd, backlog) < 0) {
        throw std::runtime_error("listen failed: " + std::string(std::strerror(errno)));
    }
}

int acceptNonblocking(int listenFd, InetAddress* peerAddr) {
    struct sockaddr_in addr{};
    socklen_t len = sizeof(addr);
#ifdef __linux__
    int connFd = ::accept4(listenFd, reinterpret_cast<struct sockaddr*>(&addr), &len,
                           SOCK_NONBLOCK | SOCK_CLOEXEC);
#else
    int connFd = ::accept(listenFd, reinterpret_cast<struct sockaddr*>(&addr), &len);
    if (connFd >= 0) {
        setNonBlocking(connFd);
    }
#endif
    if (connFd >= 0 && peerAddr != nullptr) {
        peerAddr->setSockAddrInet(addr);
    }
    return connFd;
}

void shutdownWrite(int fd) {
    ::shutdown(fd, SHUT_WR);
}

uint16_t getLocalPort(int fd) {
    struct sockaddr_in addr{};
    socklen_t len = sizeof(addr);
    if (::getsockname(fd, reinterpret_cast<struct sockaddr*>(&addr), &len) == 0) {
        return ntohs(addr.sin_port);
    }
    return 0;
}

int getSocketError(int fd) {
    int optval = 0;
    socklen_t optlen = sizeof(optval);
    if (::getsockopt(fd, SOL_SOCKET, SO_ERROR, &optval, &optlen) < 0) {
        return errno;
    }
    return optval;
}

}  // namespace net::sockets
