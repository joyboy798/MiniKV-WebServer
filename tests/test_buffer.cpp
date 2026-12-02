#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <unistd.h>
#include <vector>

#include "net/Buffer.h"
#include "net/UniqueFd.h"

namespace {

void testAppendRetrieve() {
    net::Buffer buf;
    assert(buf.readableBytes() == 0);
    assert(buf.writableBytes() == net::Buffer::kInitialSize);
    assert(buf.prependableBytes() == net::Buffer::kCheapPrepend);

    const std::string msg(200, 'x');
    buf.append(msg);
    assert(buf.readableBytes() == 200);
    assert(buf.writableBytes() == net::Buffer::kInitialSize - 200);

    const std::string part = buf.retrieveAsString(50);
    assert(part == std::string(50, 'x'));
    assert(buf.readableBytes() == 150);
    assert(buf.prependableBytes() == net::Buffer::kCheapPrepend + 50);

    const std::string rest = buf.retrieveAllAsString();
    assert(rest == std::string(150, 'x'));
    assert(buf.readableBytes() == 0);
    assert(buf.writableBytes() == net::Buffer::kInitialSize);
    assert(buf.prependableBytes() == net::Buffer::kCheapPrepend);
}

void testInternalCompactionAndGrowth() {
    net::Buffer buf;
    const size_t initialCap = buf.internalCapacity();

    buf.append(std::string(800, 'a'));
    assert(buf.readableBytes() == 800);
    assert(buf.writableBytes() == 224);

    // Consume 500 bytes -> frees 500 bytes at the front
    buf.retrieve(500);
    assert(buf.readableBytes() == 300);
    assert(buf.prependableBytes() == net::Buffer::kCheapPrepend + 500);

    // Appending 600 bytes needs 600 > 224 writable,
    // but 224 + 500 = 724 >= 600, so it should compact instead of growing!
    buf.append(std::string(600, 'b'));
    assert(buf.readableBytes() == 900);
    assert(buf.prependableBytes() == net::Buffer::kCheapPrepend);
    assert(buf.internalCapacity() == initialCap);

    // Now appending 500 bytes exceeds remaining space -> must grow
    buf.append(std::string(500, 'c'));
    assert(buf.readableBytes() == 1400);
    std::string all = buf.retrieveAllAsString();
    assert(all == std::string(300, 'a') + std::string(600, 'b') + std::string(500, 'c'));
}

void testPrependAndFindCRLF() {
    net::Buffer buf;
    buf.append("GET /index.html HTTP/1.1\r\nHost: localhost\r\n\r\n");

    const char* crlf = buf.findCRLF();
    assert(crlf != nullptr);
    std::string requestLine(buf.peek(), crlf);
    assert(requestLine == "GET /index.html HTTP/1.1");
    buf.retrieveUntil(crlf + 2);
    assert(buf.readableView() == "Host: localhost\r\n\r\n");

    buf.retrieveAll();
    buf.append("payload");
    uint32_t len = 7;
    buf.prepend(&len, sizeof(len));
    assert(buf.readableBytes() == sizeof(len) + 7);
    uint32_t decoded = 0;
    std::memcpy(&decoded, buf.peek(), sizeof(decoded));
    assert(decoded == 7);
}

void testReadWriteFdWithPipe() {
    int fds[2] = {-1, -1};
    assert(::pipe(fds) == 0);
    net::UniqueFd rfd(fds[0]);
    net::UniqueFd wfd(fds[1]);

    // Write 8192 bytes (> kInitialSize=1024) to test scatter-gather readv into extrabuf
    const std::string payload(8192, 'Z');
    net::Buffer outBuf;
    outBuf.append(payload);

    int err = 0;
    ssize_t written = outBuf.writeFd(wfd.get(), &err);
    assert(written == static_cast<ssize_t>(payload.size()));
    assert(outBuf.readableBytes() == 0);

    net::Buffer inBuf;
    ssize_t nread = inBuf.readFd(rfd.get(), &err);
    assert(nread == static_cast<ssize_t>(payload.size()));
    assert(inBuf.readableBytes() == payload.size());
    assert(inBuf.retrieveAllAsString() == payload);
}

}  // namespace

int main() {
    testAppendRetrieve();
    testInternalCompactionAndGrowth();
    testPrependAndFindCRLF();
    testReadWriteFdWithPipe();
    std::cout << "[PASS] test_buffer\n";
    return 0;
}
