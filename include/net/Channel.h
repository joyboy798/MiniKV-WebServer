#pragma once

#include <functional>
#include <memory>

namespace net {

class EventLoop;

/// Wraps a single file descriptor's interested events, active revents, and callbacks.
/// Does NOT own the file descriptor (ownership belongs to TcpConnection / Acceptor / EventLoop).
class Channel {
public:
    using EventCallback = std::function<void()>;

    static constexpr int kNoneEvent = 0;
    static constexpr int kReadEvent = 1 << 0;
    static constexpr int kWriteEvent = 1 << 1;

    Channel(EventLoop* loop, int fd) noexcept : loop_(loop), fd_(fd) {}

    Channel(const Channel&) = delete;
    Channel& operator=(const Channel&) = delete;

    void handleEvent();

    void setReadCallback(EventCallback cb) { readCallback_ = std::move(cb); }
    void setWriteCallback(EventCallback cb) { writeCallback_ = std::move(cb); }
    void setCloseCallback(EventCallback cb) { closeCallback_ = std::move(cb); }
    void setErrorCallback(EventCallback cb) { errorCallback_ = std::move(cb); }

    /// Ties this Channel to the owner object (e.g. TcpConnection) so it cannot be
    /// destroyed mid-callback.
    void tie(const std::shared_ptr<void>& obj) {
        tie_ = obj;
        tied_ = true;
    }

    int fd() const noexcept { return fd_; }
    int events() const noexcept { return events_; }
    void setRevents(int revents) noexcept { revents_ = revents; }
    bool isNoneEvent() const noexcept { return events_ == kNoneEvent; }

    void enableReading() {
        events_ |= kReadEvent;
        update();
    }
    void disableReading() {
        events_ &= ~kReadEvent;
        update();
    }
    void enableWriting() {
        events_ |= kWriteEvent;
        update();
    }
    void disableWriting() {
        events_ &= ~kWriteEvent;
        update();
    }
    void disableAll() {
        events_ = kNoneEvent;
        update();
    }

    bool isWriting() const noexcept { return (events_ & kWriteEvent) != 0; }
    bool isReading() const noexcept { return (events_ & kReadEvent) != 0; }

    int index() const noexcept { return index_; }
    void setIndex(int idx) noexcept { index_ = idx; }

    EventLoop* ownerLoop() const noexcept { return loop_; }
    void remove();

private:
    void update();
    void handleEventWithGuard();

    EventLoop* loop_;
    const int fd_;
    int events_{kNoneEvent};
    int revents_{kNoneEvent};
    int index_{-1};  // Used by Poller to track registration state

    std::weak_ptr<void> tie_;
    bool tied_{false};

    EventCallback readCallback_;
    EventCallback writeCallback_;
    EventCallback closeCallback_;
    EventCallback errorCallback_;
};

}  // namespace net
