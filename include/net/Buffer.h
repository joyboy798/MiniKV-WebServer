#pragma once

#include <sys/types.h>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace net {

/// Muduo-style non-blocking I/O buffer.
///
/// Layout:
/// +-------------------+------------------+------------------+
/// | prependable bytes |  readable bytes  |  writable bytes  |
/// |                   |     (CONTENT)    |                  |
/// +-------------------+------------------+------------------+
/// |                   |                  |                  |
/// 0      <=      readerIndex   <=   writerIndex    <=     size
class Buffer {
public:
    static constexpr size_t kCheapPrepend = 8;
    static constexpr size_t kInitialSize = 1024;

    explicit Buffer(size_t initialSize = kInitialSize)
        : buffer_(kCheapPrepend + initialSize),
          readerIndex_(kCheapPrepend),
          writerIndex_(kCheapPrepend) {
        assert(readableBytes() == 0);
        assert(writableBytes() == initialSize);
        assert(prependableBytes() == kCheapPrepend);
    }

    void swap(Buffer& rhs) noexcept {
        buffer_.swap(rhs.buffer_);
        std::swap(readerIndex_, rhs.readerIndex_);
        std::swap(writerIndex_, rhs.writerIndex_);
    }

    size_t readableBytes() const noexcept {
        return writerIndex_ - readerIndex_;
    }

    size_t writableBytes() const noexcept {
        return buffer_.size() - writerIndex_;
    }

    size_t prependableBytes() const noexcept {
        return readerIndex_;
    }

    /// Returns pointer to the start of readable data.
    const char* peek() const noexcept {
        return begin() + readerIndex_;
    }

    /// Returns a non-owning view of all readable bytes.
    std::string_view readableView() const noexcept {
        return std::string_view(peek(), readableBytes());
    }

    /// Finds the first "\r\n" in the readable region, or nullptr if not found.
    const char* findCRLF() const noexcept {
        static constexpr char kCRLF[] = "\r\n";
        const char* crlf = std::search(peek(), beginWrite(), kCRLF, kCRLF + 2);
        return crlf == beginWrite() ? nullptr : crlf;
    }

    /// Finds the first "\r\n" starting from `start` within the readable region.
    const char* findCRLF(const char* start) const noexcept {
        assert(peek() <= start);
        assert(start <= beginWrite());
        static constexpr char kCRLF[] = "\r\n";
        const char* crlf = std::search(start, beginWrite(), kCRLF, kCRLF + 2);
        return crlf == beginWrite() ? nullptr : crlf;
    }

    /// Advances readerIndex_ by `len` bytes (or resets indices if all bytes consumed).
    void retrieve(size_t len) noexcept {
        assert(len <= readableBytes());
        if (len < readableBytes()) {
            readerIndex_ += len;
        } else {
            retrieveAll();
        }
    }

    void retrieveUntil(const char* end) noexcept {
        assert(peek() <= end);
        assert(end <= beginWrite());
        retrieve(static_cast<size_t>(end - peek()));
    }

    void retrieveAll() noexcept {
        readerIndex_ = kCheapPrepend;
        writerIndex_ = kCheapPrepend;
    }

    std::string retrieveAsString(size_t len) {
        assert(len <= readableBytes());
        std::string result(peek(), len);
        retrieve(len);
        return result;
    }

    std::string retrieveAllAsString() {
        return retrieveAsString(readableBytes());
    }

    void append(std::string_view sv) {
        append(sv.data(), sv.size());
    }

    void append(const char* data, size_t len) {
        if (len == 0) {
            return;
        }
        ensureWritableBytes(len);
        std::memcpy(beginWrite(), data, len);
        hasWritten(len);
    }

    void prepend(const void* data, size_t len) {
        assert(len <= prependableBytes());
        readerIndex_ -= len;
        std::memcpy(begin() + readerIndex_, data, len);
    }

    void ensureWritableBytes(size_t len) {
        if (writableBytes() < len) {
            makeSpace(len);
        }
        assert(writableBytes() >= len);
    }

    char* beginWrite() noexcept {
        return begin() + writerIndex_;
    }

    const char* beginWrite() const noexcept {
        return begin() + writerIndex_;
    }

    void hasWritten(size_t len) noexcept {
        assert(len <= writableBytes());
        writerIndex_ += len;
    }

    void shrink(size_t reserve) {
        Buffer other(readableBytes() + reserve);
        other.append(readableView());
        swap(other);
    }

    size_t internalCapacity() const noexcept {
        return buffer_.capacity();
    }

    /// Reads data from `fd` into the buffer using scatter-gather I/O (readv)
    /// with a 64KB stack-allocated extra buffer to avoid over-allocating per connection.
    ssize_t readFd(int fd, int* savedErrno);

    /// Writes readable data to `fd` and advances readerIndex_ by the bytes written.
    ssize_t writeFd(int fd, int* savedErrno);

private:
    char* begin() noexcept {
        return buffer_.data();
    }

    const char* begin() const noexcept {
        return buffer_.data();
    }

    void makeSpace(size_t len) {
        if (writableBytes() + prependableBytes() < len + kCheapPrepend) {
            buffer_.resize(writerIndex_ + len);
        } else {
            // Move readable data to the front to reclaim consumed prependable space.
            assert(kCheapPrepend < readerIndex_);
            const size_t readable = readableBytes();
            std::copy(begin() + readerIndex_, begin() + writerIndex_, begin() + kCheapPrepend);
            readerIndex_ = kCheapPrepend;
            writerIndex_ = readerIndex_ + readable;
            assert(readable == readableBytes());
        }
    }

    std::vector<char> buffer_;
    size_t readerIndex_;
    size_t writerIndex_;
};

}  // namespace net
