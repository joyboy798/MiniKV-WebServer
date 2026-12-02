#pragma once

#include <any>
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "net/Buffer.h"
#include "net/InetAddress.h"
#include "net/UniqueFd.h"

namespace net {

class Channel;
class EventLoop;
class TcpConnection;

using TcpConnectionPtr = std::shared_ptr<TcpConnection>;
using ConnectionCallback = std::function<void(const TcpConnectionPtr&)>;
using MessageCallback = std::function<void(const TcpConnectionPtr&, Buffer*)>;
using CloseCallback = std::function<void(const TcpConnectionPtr&)>;

/// Manages the lifecycle and non-blocking I/O buffers of a single TCP connection.
class TcpConnection : public std::enable_shared_from_this<TcpConnection> {
public:
    TcpConnection(EventLoop* loop, int sockfd, const InetAddress& localAddr,
                  const InetAddress& peerAddr);
    ~TcpConnection();

    TcpConnection(const TcpConnection&) = delete;
    TcpConnection& operator=(const TcpConnection&) = delete;

    EventLoop* getLoop() const noexcept { return loop_; }
    int fd() const noexcept { return socketFd_.get(); }
    const InetAddress& localAddress() const noexcept { return localAddr_; }
    const InetAddress& peerAddress() const noexcept { return peerAddr_; }
    bool connected() const noexcept { return state_.load() == State::kConnected; }

    /// Thread-safe send: if called from a worker thread, marshals to EventLoop thread.
    void send(std::string data);
    void send(std::string_view data);

    void shutdown();
    void forceClose();

    void setContext(std::any context) { context_ = std::move(context); }
    std::any* getMutableContext() noexcept { return &context_; }

    void setConnectionCallback(ConnectionCallback cb) { connectionCallback_ = std::move(cb); }
    void setMessageCallback(MessageCallback cb) { messageCallback_ = std::move(cb); }
    void setCloseCallback(CloseCallback cb) { closeCallback_ = std::move(cb); }

    void connectEstablished();
    void connectDestroyed();

private:
    enum class State { kConnecting, kConnected, kDisconnecting, kDisconnected };

    void handleRead();
    void handleWrite();
    void handleClose();
    void handleError();

    void sendInLoop(const void* data, size_t len);
    void shutdownInLoop();
    void forceCloseInLoop();

    EventLoop* loop_;
    UniqueFd socketFd_;
    std::unique_ptr<Channel> channel_;
    std::atomic<State> state_{State::kConnecting};

    InetAddress localAddr_;
    InetAddress peerAddr_;

    Buffer inputBuffer_;
    Buffer outputBuffer_;
    std::any context_;

    ConnectionCallback connectionCallback_;
    MessageCallback messageCallback_;
    CloseCallback closeCallback_;
};

}  // namespace net
