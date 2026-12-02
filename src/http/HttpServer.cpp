#include "http/HttpServer.h"

#include <any>

#include "http/HttpParser.h"
#include "net/Buffer.h"
#include "net/TcpConnection.h"

namespace http {

HttpServer::HttpServer(net::EventLoop* loop, const net::InetAddress& listenAddr, size_t numWorkers)
    : server_(loop, listenAddr), threadPool_(numWorkers) {
    server_.setConnectionCallback([this](const net::TcpConnectionPtr& conn) { onConnection(conn); });
    server_.setMessageCallback(
        [this](const net::TcpConnectionPtr& conn, net::Buffer* buf) { onMessage(conn, buf); });
}

void HttpServer::start() {
    server_.start();
}

void HttpServer::onConnection(const net::TcpConnectionPtr& conn) {
    if (conn->connected()) {
        conn->setContext(HttpParser{});
    }
}

void HttpServer::onMessage(const net::TcpConnectionPtr& conn, net::Buffer* buf) {
    auto* parser = std::any_cast<HttpParser>(conn->getMutableContext());
    while (buf->readableBytes() > 0) {
        HttpParser::ParseResult res = parser->parse(buf);
        if (res == HttpParser::ParseResult::kError) {
            conn->send(buildResponse(400, "Bad Request", "text/plain", "400 Bad Request\n", false));
            conn->shutdown();
            return;
        }
        if (res == HttpParser::ParseResult::kNeedMore) {
            break;
        }

        HttpRequest req = parser->takeRequest();
        bool keepAlive = req.keepAlive();

        // Offload request processing to worker thread pool
        threadPool_.post([this, conn, req = std::move(req), keepAlive]() {
            std::string resp = handleRequest(req);
            conn->send(std::move(resp));
            if (!keepAlive) {
                conn->shutdown();
            }
        });
    }
}

std::string HttpServer::handleRequest(const HttpRequest& req) {
    bool keepAlive = req.keepAlive();

    if (req.method == "GET" && req.path == "/health") {
        std::string body = "{\"status\":\"ok\",\"keys\":" + std::to_string(store_.size()) + "}\n";
        return buildResponse(200, "OK", "application/json", body, keepAlive);
    }

    if (req.path == "/kv") {
        std::string key = req.getQueryParam("key");
        if (key.empty()) {
            return buildResponse(400, "Bad Request", "application/json",
                                     "{\"error\":\"missing key\"}\n", keepAlive);
        }

        if (req.method == "GET") {
            auto val = store_.get(key);
            if (!val.has_value()) {
                return buildResponse(404, "Not Found", "application/json",
                                     "{\"error\":\"not found\"}\n", keepAlive);
            }
            return buildResponse(200, "OK", "text/plain", *val, keepAlive);
        }

        if (req.method == "POST" || req.method == "PUT") {
            uint64_t ttlMs = 0;
            std::string ttlStr = req.getQueryParam("ttl_ms");
            if (!ttlStr.empty()) {
                ttlMs = static_cast<uint64_t>(std::strtoull(ttlStr.c_str(), nullptr, 10));
            }
            store_.set(std::move(key), req.body, ttlMs);
            return buildResponse(200, "OK", "application/json", "{\"ok\":true}\n", keepAlive);
        }

        if (req.method == "DELETE") {
            bool removed = store_.del(key);
            if (!removed) {
                return buildResponse(404, "Not Found", "application/json",
                                     "{\"error\":\"not found\"}\n", keepAlive);
            }
            return buildResponse(200, "OK", "application/json", "{\"deleted\":true}\n", keepAlive);
        }
    }

    return buildResponse(404, "Not Found", "text/plain", "404 Not Found\n", keepAlive);
}

std::string HttpServer::buildResponse(int statusCode, const std::string& statusText,
                                      const std::string& contentType, const std::string& body,
                                      bool keepAlive) {
    std::string resp;
    resp.reserve(128 + body.size());
    resp += "HTTP/1.1 " + std::to_string(statusCode) + " " + statusText + "\r\n";
    resp += "Content-Type: " + contentType + "\r\n";
    resp += "Content-Length: " + std::to_string(body.size()) + "\r\n";
    resp += std::string("Connection: ") + (keepAlive ? "keep-alive" : "close") + "\r\n";
    resp += "\r\n";
    resp += body;
    return resp;
}

}  // namespace http
