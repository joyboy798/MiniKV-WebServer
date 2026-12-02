#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <unordered_map>

#include "net/InetAddress.h"
#include "net/TcpConnection.h"
#include "net/UniqueFd.h"

namespace net {

class Channel;
class EventLoop;

/// Reactor-based TCP server managing accept() and active TcpConnections.
class TcpServer {
public:
    TcpServer(EventLoop* loop, const InetAddress& listenAddr);
    ~TcpServer();

    TcpServer(const TcpServer&) = delete;
    TcpServer& operator=(const TcpServer&) = delete;

    void start();
    uint16_t boundPort() const noexcept { return boundPort_; }

    void setConnectionCallback(ConnectionCallback cb) { connectionCallback_ = std::move(cb); }
    void setMessageCallback(MessageCallback cb) { messageCallback_ = std::move(cb); }

private:
    void handleAccept();
    void removeConnection(const TcpConnectionPtr& conn);

    EventLoop* loop_;
    InetAddress listenAddr_;
    UniqueFd listenFd_;
    std::unique_ptr<Channel> acceptChannel_;
    uint16_t boundPort_{0};
    std::atomic<bool> started_{false};

    std::unordered_map<int, TcpConnectionPtr> connections_;
    ConnectionCallback connectionCallback_;
    MessageCallback messageCallback_;
};

}  // namespace net
