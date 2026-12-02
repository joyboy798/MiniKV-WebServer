#include "net/TcpConnection.h"

#include <unistd.h>

#include <cassert>
#include <cerrno>
#include <cstring>

#include "net/Channel.h"
#include "net/EventLoop.h"
#include "net/SocketOps.h"

namespace net {

TcpConnection::TcpConnection(EventLoop* loop, int sockfd, const InetAddress& localAddr,
                             const InetAddress& peerAddr)
    : loop_(loop),
      socketFd_(sockfd),
      channel_(std::make_unique<Channel>(loop, sockfd)),
      localAddr_(localAddr),
      peerAddr_(peerAddr) {
    channel_->setReadCallback([this]() { handleRead(); });
    channel_->setWriteCallback([this]() { handleWrite(); });
    channel_->setCloseCallback([this]() { handleClose(); });
    channel_->setErrorCallback([this]() { handleError(); });
    sockets::setTcpNoDelay(socketFd_.get(), true);
}

TcpConnection::~TcpConnection() {
    assert(state_.load() == State::kDisconnected);
}

void TcpConnection::send(std::string data) {
    if (state_.load() != State::kConnected) {
        return;
    }
    if (loop_->isInLoopThread()) {
        sendInLoop(data.data(), data.size());
    } else {
        auto self = shared_from_this();
        loop_->runInLoop([self, msg = std::move(data)]() {
            self->sendInLoop(msg.data(), msg.size());
        });
    }
}

void TcpConnection::send(std::string_view data) {
    send(std::string(data));
}

void TcpConnection::sendInLoop(const void* data, size_t len) {
    assert(loop_->isInLoopThread());
    if (state_.load() == State::kDisconnected) {
        return;
    }

    ssize_t nwrote = 0;
    size_t remaining = len;
    bool faultError = false;

    // Try direct write if nothing is queued in outputBuffer_ yet.
    if (!channel_->isWriting() && outputBuffer_.readableBytes() == 0) {
        nwrote = ::write(socketFd_.get(), data, len);
        if (nwrote >= 0) {
            remaining = len - static_cast<size_t>(nwrote);
        } else {
            nwrote = 0;
            if (errno != EWOULDBLOCK && errno != EAGAIN) {
                if (errno == EPIPE || errno == ECONNRESET) {
                    faultError = true;
                }
            }
        }
    }

    if (!faultError && remaining > 0) {
        outputBuffer_.append(static_cast<const char*>(data) + nwrote, remaining);
        if (!channel_->isWriting()) {
            channel_->enableWriting();
        }
    }
}

void TcpConnection::shutdown() {
    State expected = State::kConnected;
    if (state_.compare_exchange_strong(expected, State::kDisconnecting)) {
        auto self = shared_from_this();
        loop_->runInLoop([self]() { self->shutdownInLoop(); });
    }
}

void TcpConnection::shutdownInLoop() {
    assert(loop_->isInLoopThread());
    if (!channel_->isWriting()) {
        sockets::shutdownWrite(socketFd_.get());
    }
}

void TcpConnection::forceClose() {
    State expected = State::kConnected;
    if (state_.compare_exchange_strong(expected, State::kDisconnecting) ||
        state_.load() == State::kDisconnecting) {
        auto self = shared_from_this();
        loop_->queueInLoop([self]() { self->forceCloseInLoop(); });
    }
}

void TcpConnection::forceCloseInLoop() {
    assert(loop_->isInLoopThread());
    if (state_.load() == State::kConnected || state_.load() == State::kDisconnecting) {
        handleClose();
    }
}

void TcpConnection::connectEstablished() {
    assert(loop_->isInLoopThread());
    assert(state_.load() == State::kConnecting);
    state_.store(State::kConnected);
    channel_->tie(shared_from_this());
    channel_->enableReading();

    if (connectionCallback_) {
        connectionCallback_(shared_from_this());
    }
}

void TcpConnection::connectDestroyed() {
    assert(loop_->isInLoopThread());
    if (state_.load() == State::kConnected || state_.load() == State::kDisconnecting) {
        state_.store(State::kDisconnected);
        channel_->disableAll();
        if (connectionCallback_) {
            connectionCallback_(shared_from_this());
        }
    }
    channel_->remove();
}

void TcpConnection::handleRead() {
    assert(loop_->isInLoopThread());
    int savedErrno = 0;
    ssize_t n = inputBuffer_.readFd(socketFd_.get(), &savedErrno);
    if (n > 0) {
        if (messageCallback_) {
            messageCallback_(shared_from_this(), &inputBuffer_);
        }
    } else if (n == 0) {
        handleClose();
    } else {
        if (savedErrno != EAGAIN && savedErrno != EWOULDBLOCK) {
            handleError();
        }
    }
}

void TcpConnection::handleWrite() {
    assert(loop_->isInLoopThread());
    if (channel_->isWriting()) {
        int savedErrno = 0;
        ssize_t n = outputBuffer_.writeFd(socketFd_.get(), &savedErrno);
        if (n > 0) {
            if (outputBuffer_.readableBytes() == 0) {
                // Disable POLLOUT/EPOLLOUT immediately in LT mode to avoid busy loop!
                channel_->disableWriting();
                if (state_.load() == State::kDisconnecting) {
                    shutdownInLoop();
                }
            }
        }
    }
}

void TcpConnection::handleClose() {
    assert(loop_->isInLoopThread());
    state_.store(State::kDisconnected);
    channel_->disableAll();

    TcpConnectionPtr guardThis(shared_from_this());
    if (connectionCallback_) {
        connectionCallback_(guardThis);
    }
    if (closeCallback_) {
        closeCallback_(guardThis);
    }
}

void TcpConnection::handleError() {
    (void)sockets::getSocketError(socketFd_.get());
}

}  // namespace net
