#include <csignal>
#include <cstdlib>
#include <iostream>

#include "http/HttpServer.h"
#include "net/EventLoop.h"
#include "net/InetAddress.h"

namespace {
net::EventLoop* g_loop = nullptr;

void handleSignal(int) {
    if (g_loop != nullptr) {
        g_loop->quit();
    }
}
}  // namespace

int main(int argc, char* argv[]) {
    uint16_t port = 8080;
    size_t workers = 4;
    if (argc >= 2) {
        port = static_cast<uint16_t>(std::atoi(argv[1]));
    }
    if (argc >= 3) {
        workers = static_cast<size_t>(std::atoi(argv[2]));
    }

    std::signal(SIGPIPE, SIG_IGN);
    std::signal(SIGINT, handleSignal);
    std::signal(SIGTERM, handleSignal);

    net::EventLoop loop;
    g_loop = &loop;

    http::HttpServer server(&loop, net::InetAddress(port), workers);
    server.start();
    std::cout << "mini-kv-web-server listening on 0.0.0.0:" << server.boundPort()
              << " with " << workers << " worker threads\n";

    loop.loop();
    g_loop = nullptr;
    return 0;
}
