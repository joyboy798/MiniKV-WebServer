#include "http/HttpParser.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

#include "net/Buffer.h"

namespace http {

namespace {
std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string trim(std::string_view sv) {
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t')) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t')) {
        sv.remove_suffix(1);
    }
    return std::string(sv);
}
}  // namespace

bool HttpRequest::keepAlive() const {
    auto it = headers.find("connection");
    if (it != headers.end()) {
        std::string val = toLower(it->second);
        if (val == "close") {
            return false;
        }
        if (val == "keep-alive") {
            return true;
        }
    }
    return version == "HTTP/1.1";
}

std::string HttpRequest::getQueryParam(const std::string& key) const {
    size_t pos = 0;
    while (pos < query.size()) {
        size_t amp = query.find('&', pos);
        std::string_view pair = (amp == std::string::npos)
                                    ? std::string_view(query).substr(pos)
                                    : std::string_view(query).substr(pos, amp - pos);
        size_t eq = pair.find('=');
        if (eq != std::string_view::npos && pair.substr(0, eq) == key) {
            return std::string(pair.substr(eq + 1));
        }
        if (amp == std::string::npos) {
            break;
        }
        pos = amp + 1;
    }
    return {};
}

HttpParser::ParseResult HttpParser::parse(net::Buffer* buf) {
    while (state_ != State::kGotAll && state_ != State::kError) {
        if (state_ == State::kExpectRequestLine) {
            const char* crlf = buf->findCRLF();
            if (!crlf) {
                return ParseResult::kNeedMore;
            }
            if (!parseRequestLine(buf->peek(), crlf)) {
                state_ = State::kError;
                return ParseResult::kError;
            }
            buf->retrieveUntil(crlf + 2);
            state_ = State::kExpectHeaders;
        } else if (state_ == State::kExpectHeaders) {
            const char* crlf = buf->findCRLF();
            if (!crlf) {
                return ParseResult::kNeedMore;
            }
            if (crlf == buf->peek()) {
                // Empty line "\r\n" ends headers
                buf->retrieveUntil(crlf + 2);
                auto it = request_.headers.find("content-length");
                if (it != request_.headers.end()) {
                    contentLength_ = static_cast<size_t>(std::strtoull(it->second.c_str(), nullptr, 10));
                } else {
                    contentLength_ = 0;
                }
                if (contentLength_ > 0) {
                    state_ = State::kExpectBody;
                } else {
                    state_ = State::kGotAll;
                }
            } else {
                const char* colon = std::find(buf->peek(), crlf, ':');
                if (colon == crlf) {
                    state_ = State::kError;
                    return ParseResult::kError;
                }
                std::string key = toLower(trim(std::string_view(buf->peek(), static_cast<size_t>(colon - buf->peek()))));
                std::string val = trim(std::string_view(colon + 1, static_cast<size_t>(crlf - (colon + 1))));
                request_.headers[std::move(key)] = std::move(val);
                buf->retrieveUntil(crlf + 2);
            }
        } else if (state_ == State::kExpectBody) {
            if (buf->readableBytes() < contentLength_) {
                return ParseResult::kNeedMore;
            }
            request_.body = buf->retrieveAsString(contentLength_);
            state_ = State::kGotAll;
        }
    }
    return (state_ == State::kGotAll) ? ParseResult::kComplete : ParseResult::kError;
}

bool HttpParser::parseRequestLine(const char* begin, const char* end) {
    const char* space1 = std::find(begin, end, ' ');
    if (space1 == end) {
        return false;
    }
    request_.method.assign(begin, space1);

    const char* start2 = space1 + 1;
    const char* space2 = std::find(start2, end, ' ');
    if (space2 == end) {
        return false;
    }
    const char* qmark = std::find(start2, space2, '?');
    if (qmark != space2) {
        request_.path.assign(start2, qmark);
        request_.query.assign(qmark + 1, space2);
    } else {
        request_.path.assign(start2, space2);
    }

    request_.version.assign(space2 + 1, end);
    return request_.version.rfind("HTTP/1.", 0) == 0;
}

HttpRequest HttpParser::takeRequest() {
    HttpRequest req = std::move(request_);
    reset();
    return req;
}

void HttpParser::reset() {
    state_ = State::kExpectRequestLine;
    request_ = HttpRequest{};
    contentLength_ = 0;
}

}  // namespace http
