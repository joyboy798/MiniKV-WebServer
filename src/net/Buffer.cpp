#include "net/Buffer.h"

#include <sys/uio.h>
#include <unistd.h>

#include <cerrno>

namespace net {

ssize_t Buffer::readFd(int fd, int* savedErrno) {
    // 64KB stack buffer: prevents allocating huge per-connection heap buffers
    // while still reading large bursts in a single syscall.
    char extrabuf[65536];
    struct iovec vec[2];

    const size_t writable = writableBytes();
    vec[0].iov_base = beginWrite();
    vec[0].iov_len = writable;
    vec[1].iov_base = extrabuf;
    vec[1].iov_len = sizeof(extrabuf);

    // If buffer_ already has >= 64KB writable space, we only need vec[0].
    const int iovcnt = (writable < sizeof(extrabuf)) ? 2 : 1;
    const ssize_t n = ::readv(fd, vec, iovcnt);

    if (n < 0) {
        if (savedErrno != nullptr) {
            *savedErrno = errno;
        }
    } else if (static_cast<size_t>(n) <= writable) {
        writerIndex_ += static_cast<size_t>(n);
    } else {
        writerIndex_ = buffer_.size();
        append(extrabuf, static_cast<size_t>(n) - writable);
    }
    return n;
}

ssize_t Buffer::writeFd(int fd, int* savedErrno) {
    const size_t readable = readableBytes();
    if (readable == 0) {
        return 0;
    }

    const ssize_t n = ::write(fd, peek(), readable);
    if (n < 0) {
        if (savedErrno != nullptr) {
            *savedErrno = errno;
        }
    } else {
        retrieve(static_cast<size_t>(n));
    }
    return n;
}

}  // namespace net
