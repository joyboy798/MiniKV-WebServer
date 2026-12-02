#pragma once

#include <string>
#include <unordered_map>

namespace net {
class Buffer;
}

namespace http {

struct HttpRequest {
    std::string method;
    std::string path;
    std::string query;
    std::string version;
    std::unordered_map<std::string, std::string> headers;
    std::string body;

    bool keepAlive() const;
    std::string getQueryParam(const std::string& key) const;
};

/// Incremental HTTP/1.1 state-machine parser handling TCP sticky/partial packets.
class HttpParser {
public:
    enum class ParseResult { kNeedMore, kComplete, kError };

    ParseResult parse(net::Buffer* buf);
    const HttpRequest& request() const noexcept { return request_; }
    HttpRequest takeRequest();
    void reset();

private:
    enum class State { kExpectRequestLine, kExpectHeaders, kExpectBody, kGotAll, kError };

    bool parseRequestLine(const char* begin, const char* end);

    State state_{State::kExpectRequestLine};
    HttpRequest request_;
    size_t contentLength_{0};
};

}  // namespace http
