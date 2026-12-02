#include "net/EventLoop.h"

#include <unistd.h>

#include <cassert>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <stdexcept>

#ifdef __linux__
#include <sys/eventfd.h>
#endif

#include "net/Channel.h"
#include "net/Poller.h"
#include "net/SocketOps.h"

namespace net {

namespace {
constexpr int kPollTimeoutMs = 1000;
}  // namespace

EventLoop::EventLoop()
    : threadId_(std::this_thread::get_id()),
      poller_(Poller::createDefaultPoller(this)) {
#ifdef __linux__
    int efd = ::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (efd < 0) {
        throw std::runtime_error("eventfd failed: " + std::string(std::strerror(errno)));
    }
    wakeupFd_.reset(efd);
    wakeupChannel_ = std::make_unique<Channel>(this, wakeupFd_.get());
#else
    int fds[2] = {-1, -1};
    if (::pipe(fds) != 0) {
        throw std::runtime_error("pipe failed: " + std::string(std::strerror(errno)));
    }
    sockets::setNonBlocking(fds[0]);
    sockets::setNonBlocking(fds[1]);
    wakeupReadFd_.reset(fds[0]);
    wakeupWriteFd_.reset(fds[1]);
    wakeupChannel_ = std::make_unique<Channel>(this, wakeupReadFd_.get());
#endif
    wakeupChannel_->setReadCallback([this]() { handleWakeupRead(); });
    wakeupChannel_->enableReading();
}

EventLoop::~EventLoop() {
    wakeupChannel_->disableAll();
    wakeupChannel_->remove();
}

void EventLoop::loop() {
    assert(!looping_.load());
    assert(isInLoopThread());
    looping_.store(true);
    quit_.store(false);

    while (!quit_.load()) {
        activeChannels_.clear();
        poller_->poll(kPollTimeoutMs, &activeChannels_);
        for (Channel* channel : activeChannels_) {
            channel->handleEvent();
        }
        doPendingFunctors();
    }

    looping_.store(false);
}

void EventLoop::quit() {
    quit_.store(true);
    if (!isInLoopThread()) {
        wakeup();
    }
}

void EventLoop::runInLoop(Functor cb) {
    if (isInLoopThread()) {
        cb();
    } else {
        queueInLoop(std::move(cb));
    }
}

void EventLoop::queueInLoop(Functor cb) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pendingFunctors_.push_back(std::move(cb));
    }
    if (!isInLoopThread() || callingPendingFunctors_.load()) {
        wakeup();
    }
}

void EventLoop::wakeup() {
    uint64_t one = 1;
#ifdef __linux__
    ssize_t n = ::write(wakeupFd_.get(), &one, sizeof(one));
#else
    ssize_t n = ::write(wakeupWriteFd_.get(), &one, sizeof(one));
#endif
    (void)n;
}

void EventLoop::handleWakeupRead() {
    uint64_t buf[8];
#ifdef __linux__
    ssize_t n = ::read(wakeupFd_.get(), buf, sizeof(uint64_t));
#else
    ssize_t n = ::read(wakeupReadFd_.get(), buf, sizeof(buf));
#endif
    (void)n;
}

void EventLoop::updateChannel(Channel* channel) {
    assert(channel->ownerLoop() == this);
    assert(isInLoopThread());
    poller_->updateChannel(channel);
}

void EventLoop::removeChannel(Channel* channel) {
    assert(channel->ownerLoop() == this);
    assert(isInLoopThread());
    poller_->removeChannel(channel);
}

void EventLoop::doPendingFunctors() {
    std::vector<Functor> functors;
    callingPendingFunctors_.store(true);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        functors.swap(pendingFunctors_);
    }
    for (const auto& functor : functors) {
        functor();
    }
    callingPendingFunctors_.store(false);
}

}  // namespace net
