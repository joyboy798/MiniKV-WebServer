#pragma once

#include <cstdint>
#include <string>

#include "base/ThreadPool.h"
#include "kv/KvStore.h"
#include "net/TcpServer.h"

namespace net {
class Buffer;
class EventLoop;
class InetAddress;
}  // namespace net

namespace http {

struct HttpRequest;

/// Lightweight HTTP/1.1 + Sharded KV Server backed by Reactor (epoll/poll) + ThreadPool.
class HttpServer {
public:
    HttpServer(net::EventLoop* loop, const net::InetAddress& listenAddr, size_t numWorkers = 4);

    void start();
    uint16_t boundPort() const noexcept { return server_.boundPort(); }
    kv::KvStore& store() noexcept { return store_; }

private:
    void onConnection(const net::TcpConnectionPtr& conn);
    void onMessage(const net::TcpConnectionPtr& conn, net::Buffer* buf);
    std::string handleRequest(const HttpRequest& req);
    static std::string buildResponse(int statusCode, const std::string& statusText,
                                     const std::string& contentType, const std::string& body,
                                     bool keepAlive);

    net::TcpServer server_;
    base::ThreadPool threadPool_;
    kv::KvStore store_;
};

}  // namespace http
