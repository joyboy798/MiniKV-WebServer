#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <cassert>
#include <cstring>
#include <iostream>
#include <string>
#include <thread>

#include "http/HttpServer.h"
#include "net/EventLoop.h"
#include "net/InetAddress.h"
#include "net/UniqueFd.h"

namespace {

int connectLoopback(uint16_t port) {
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    assert(fd >= 0);
    struct sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    assert(::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr) == 1);
    int rc = ::connect(fd, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr));
    assert(rc == 0);
    return fd;
}

std::string sendAndRecvOnce(uint16_t port, const std::string& rawReq) {
    net::UniqueFd sock(connectLoopback(port));
    size_t sent = 0;
    while (sent < rawReq.size()) {
        ssize_t n = ::send(sock.get(), rawReq.data() + sent, rawReq.size() - sent, 0);
        assert(n > 0);
        sent += static_cast<size_t>(n);
    }

    std::string resp;
    char buf[4096];
    while (true) {
        ssize_t n = ::recv(sock.get(), buf, sizeof(buf), 0);
        if (n <= 0) {
            break;
        }
        resp.append(buf, static_cast<size_t>(n));
    }
    return resp;
}

}  // namespace

int main() {
    net::EventLoop* loopPtr = nullptr;
    std::atomic<uint16_t> port{0};
    std::atomic<bool> ready{false};

    std::thread serverThread([&]() {
        net::EventLoop loop;
        loopPtr = &loop;
        http::HttpServer server(&loop, net::InetAddress(0, true), 4);
        server.start();
        port.store(server.boundPort());
        ready.store(true);
        loop.loop();
    });

    while (!ready.load()) {
        std::this_thread::yield();
    }
    const uint16_t p = port.load();

    // 1. POST /kv?key=lang
    {
        std::string req =
            "POST /kv?key=lang HTTP/1.1\r\n"
            "Host: localhost\r\n"
            "Content-Length: 5\r\n"
            "Connection: close\r\n\r\n"
            "C++17";
        std::string resp = sendAndRecvOnce(p, req);
        assert(resp.find("200 OK") != std::string::npos);
        assert(resp.find("{\"ok\":true}") != std::string::npos);
    }

    // 2. GET /kv?key=lang
    {
        std::string req =
            "GET /kv?key=lang HTTP/1.1\r\n"
            "Host: localhost\r\n"
            "Connection: close\r\n\r\n";
        std::string resp = sendAndRecvOnce(p, req);
        assert(resp.find("200 OK") != std::string::npos);
        assert(resp.find("\r\n\r\nC++17") != std::string::npos);
    }

    // 3. GET /health
    {
        std::string req =
            "GET /health HTTP/1.1\r\n"
            "Host: localhost\r\n"
            "Connection: close\r\n\r\n";
        std::string resp = sendAndRecvOnce(p, req);
        assert(resp.find("200 OK") != std::string::npos);
        assert(resp.find("\"keys\":1") != std::string::npos);
    }

    // 4. DELETE /kv?key=lang then GET -> 404
    {
        std::string delReq =
            "DELETE /kv?key=lang HTTP/1.1\r\n"
            "Host: localhost\r\n"
            "Connection: close\r\n\r\n";
        std::string delResp = sendAndRecvOnce(p, delReq);
        assert(delResp.find("200 OK") != std::string::npos);

        std::string getReq =
            "GET /kv?key=lang HTTP/1.1\r\n"
            "Host: localhost\r\n"
            "Connection: close\r\n\r\n";
        std::string getResp = sendAndRecvOnce(p, getReq);
        assert(getResp.find("404 Not Found") != std::string::npos);
    }

    loopPtr->quit();
    serverThread.join();
    std::cout << "[PASS] test_http_kv_e2e\n";
    return 0;
}
