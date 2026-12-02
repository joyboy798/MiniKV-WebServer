#pragma once

#include <unistd.h>

#include <utility>

namespace net {

/// RAII wrapper for a POSIX file descriptor with exclusive ownership (move-only).
/// Guarantees ::close(fd) on destruction and prevents double-close / fd leaks.
class UniqueFd {
public:
    explicit UniqueFd(int fd = -1) noexcept : fd_(fd) {}

    ~UniqueFd() {
        reset();
    }

    UniqueFd(const UniqueFd&) = delete;
    UniqueFd& operator=(const UniqueFd&) = delete;

    UniqueFd(UniqueFd&& other) noexcept : fd_(other.release()) {}

    UniqueFd& operator=(UniqueFd&& other) noexcept {
        if (this != &other) {
            reset(other.release());
        }
        return *this;
    }

    int get() const noexcept {
        return fd_;
    }

    bool valid() const noexcept {
        return fd_ >= 0;
    }

    explicit operator bool() const noexcept {
        return valid();
    }

    /// Relinquishes ownership and returns the underlying fd without closing it.
    int release() noexcept {
        int fd = fd_;
        fd_ = -1;
        return fd;
    }

    /// Closes the currently owned fd (if valid) and takes ownership of new_fd.
    void reset(int new_fd = -1) noexcept {
        if (fd_ >= 0 && fd_ != new_fd) {
            // On Linux/POSIX, ::close() always releases the fd even if it returns EINTR;
            // retrying close() in a multithreaded process risks closing a reused fd.
            ::close(fd_);
        }
        fd_ = new_fd;
    }

    void swap(UniqueFd& other) noexcept {
        std::swap(fd_, other.fd_);
    }

private:
    int fd_;
};

inline void swap(UniqueFd& lhs, UniqueFd& rhs) noexcept {
    lhs.swap(rhs);
}

}  // namespace net
