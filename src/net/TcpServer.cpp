#include "net/TcpServer.h"

#include <cassert>
#include <cerrno>

#include "net/Channel.h"
#include "net/EventLoop.h"
#include "net/SocketOps.h"

namespace net {

TcpServer::TcpServer(EventLoop* loop, const InetAddress& listenAddr)
    : loop_(loop),
      listenAddr_(listenAddr),
      listenFd_(sockets::createNonblockingTcpSocket()),
      acceptChannel_(std::make_unique<Channel>(loop, listenFd_.get())) {
    sockets::setReuseAddr(listenFd_.get(), true);
    sockets::setReusePort(listenFd_.get(), true);
    sockets::bindOrDie(listenFd_.get(), listenAddr_);
    boundPort_ = sockets::getLocalPort(listenFd_.get());
    acceptChannel_->setReadCallback([this]() { handleAccept(); });
}

TcpServer::~TcpServer() {
    assert(loop_->isInLoopThread());
    acceptChannel_->disableAll();
    acceptChannel_->remove();
    for (auto& [fd, conn] : connections_) {
        TcpConnectionPtr c(conn);
        conn.reset();
        c->getLoop()->runInLoop([c]() { c->connectDestroyed(); });
    }
    connections_.clear();
}

void TcpServer::start() {
    if (!started_.exchange(true)) {
        sockets::listenOrDie(listenFd_.get());
        loop_->runInLoop([this]() { acceptChannel_->enableReading(); });
    }
}

void TcpServer::handleAccept() {
    assert(loop_->isInLoopThread());
    // Loop accept() to drain all pending connections in the backlog
    while (true) {
        InetAddress peerAddr;
        int connFd = sockets::acceptNonblocking(listenFd_.get(), &peerAddr);
        if (connFd < 0) {
            break;
        }
        InetAddress localAddr(boundPort_);
        auto conn = std::make_shared<TcpConnection>(loop_, connFd, localAddr, peerAddr);
        connections_[connFd] = conn;
        conn->setConnectionCallback(connectionCallback_);
        conn->setMessageCallback(messageCallback_);
        conn->setCloseCallback([this](const TcpConnectionPtr& c) { removeConnection(c); });
        conn->connectEstablished();
    }
}

void TcpServer::removeConnection(const TcpConnectionPtr& conn) {
    assert(loop_->isInLoopThread());
    connections_.erase(conn->fd());
    loop_->queueInLoop([conn]() { conn->connectDestroyed(); });
}

}  // namespace net
