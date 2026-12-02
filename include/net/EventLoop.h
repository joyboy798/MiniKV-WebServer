#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "net/UniqueFd.h"

namespace net {

class Channel;
class Poller;

/// Single-threaded Reactor event loop ("one loop per thread").
class EventLoop {
public:
    using Functor = std::function<void()>;

    EventLoop();
    ~EventLoop();

    EventLoop(const EventLoop&) = delete;
    EventLoop& operator=(const EventLoop&) = delete;

    void loop();
    void quit();

    /// Executes `cb` immediately if called in the loop thread; otherwise queues it.
    void runInLoop(Functor cb);

    /// Queues `cb` into the loop thread and wakes up the poller.
    void queueInLoop(Functor cb);

    void wakeup();

    void updateChannel(Channel* channel);
    void removeChannel(Channel* channel);

    bool isInLoopThread() const noexcept {
        return threadId_ == std::this_thread::get_id();
    }

private:
    void handleWakeupRead();
    void doPendingFunctors();

    std::atomic<bool> looping_{false};
    std::atomic<bool> quit_{false};
    std::atomic<bool> callingPendingFunctors_{false};

    const std::thread::id threadId_;
    std::unique_ptr<Poller> poller_;

#ifdef __linux__
    UniqueFd wakeupFd_;
#else
    UniqueFd wakeupReadFd_;
    UniqueFd wakeupWriteFd_;
#endif
    std::unique_ptr<Channel> wakeupChannel_;

    std::vector<Channel*> activeChannels_;
    std::mutex mutex_;
    std::vector<Functor> pendingFunctors_;
};

}  // namespace net
