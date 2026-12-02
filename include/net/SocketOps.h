#pragma once

#include <cstdint>

namespace net {

class InetAddress;

namespace sockets {

/// Creates a non-blocking TCP IPv4 socket with FD_CLOEXEC.
int createNonblockingTcpSocket();

void setNonBlocking(int fd);
void setReuseAddr(int fd, bool on);
void setReusePort(int fd, bool on);
void setTcpNoDelay(int fd, bool on);

void bindOrDie(int fd, const InetAddress& addr);
void listenOrDie(int fd, int backlog = 1024);

/// Accepts a new connection and sets it to non-blocking + FD_CLOEXEC.
/// Returns -1 on EAGAIN/EWOULDBLOCK or error (check errno).
int acceptNonblocking(int listenFd, InetAddress* peerAddr);

void shutdownWrite(int fd);
uint16_t getLocalPort(int fd);
int getSocketError(int fd);

}  // namespace sockets
}  // namespace net
