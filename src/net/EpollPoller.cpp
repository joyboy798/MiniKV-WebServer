#ifdef __linux__

#include "net/Poller.h"

#include <poll.h>
#include <sys/epoll.h>
#include <unistd.h>

#include <cassert>
#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "net/Channel.h"
#include "net/UniqueFd.h"

namespace net {

namespace {
constexpr int kNew = -1;
constexpr int kAdded = 1;
constexpr int kDeleted = 2;

uint32_t toEpollEvents(int channelEvents) {
    uint32_t ev = 0;
    if (channelEvents & Channel::kReadEvent) {
        ev |= EPOLLIN | EPOLLPRI | EPOLLRDHUP;
    }
    if (channelEvents & Channel::kWriteEvent) {
        ev |= EPOLLOUT;
    }
    return ev;
}

int fromEpollEvents(uint32_t epollEvents) {
    int rev = 0;
    if (epollEvents & (EPOLLIN | EPOLLPRI)) {
        rev |= POLLIN;
    }
    if (epollEvents & EPOLLOUT) {
        rev |= POLLOUT;
    }
    if (epollEvents & EPOLLHUP) {
        rev |= POLLHUP;
    }
    if (epollEvents & EPOLLRDHUP) {
        rev |= POLLRDHUP;
    }
    if (epollEvents & EPOLLERR) {
        rev |= POLLERR;
    }
    return rev;
}
}  // namespace

/// Linux epoll(7) implementation of Poller (LT mode for safe non-starving reads).
class EpollPoller : public Poller {
public:
    explicit EpollPoller(EventLoop* loop)
        : Poller(loop),
          epollFd_(::epoll_create1(EPOLL_CLOEXEC)),
          events_(kInitEventListSize) {
        if (!epollFd_.valid()) {
            throw std::runtime_error("epoll_create1 failed: " +
                                     std::string(std::strerror(errno)));
        }
    }

    void poll(int timeoutMs, ChannelList* activeChannels) override {
        int numEvents = ::epoll_wait(epollFd_.get(), events_.data(),
                                     static_cast<int>(events_.size()), timeoutMs);
        int savedErrno = errno;
        if (numEvents > 0) {
            fillActiveChannels(numEvents, activeChannels);
            if (static_cast<size_t>(numEvents) == events_.size()) {
                events_.resize(events_.size() * 2);
            }
        } else if (numEvents < 0 && savedErrno != EINTR) {
            errno = savedErrno;
        }
    }

    void updateChannel(Channel* channel) override {
        const int index = channel->index();
        const int fd = channel->fd();
        if (index == kNew || index == kDeleted) {
            if (index == kNew) {
                assert(channels_.find(fd) == channels_.end());
                channels_[fd] = channel;
            } else {
                assert(channels_.find(fd) != channels_.end());
                assert(channels_[fd] == channel);
            }
            channel->setIndex(kAdded);
            update(EPOLL_CTL_ADD, channel);
        } else {
            assert(channels_.find(fd) != channels_.end());
            assert(channels_[fd] == channel);
            if (channel->isNoneEvent()) {
                update(EPOLL_CTL_DEL, channel);
                channel->setIndex(kDeleted);
            } else {
                update(EPOLL_CTL_MOD, channel);
            }
        }
    }

    void removeChannel(Channel* channel) override {
        const int fd = channel->fd();
        const int index = channel->index();
        assert(channels_.find(fd) != channels_.end());
        assert(channels_[fd] == channel);
        assert(channel->isNoneEvent());
        channels_.erase(fd);
        if (index == kAdded) {
            update(EPOLL_CTL_DEL, channel);
        }
        channel->setIndex(kNew);
    }

private:
    static constexpr size_t kInitEventListSize = 64;

    void fillActiveChannels(int numEvents, ChannelList* activeChannels) const {
        for (int i = 0; i < numEvents; ++i) {
            auto* channel = static_cast<Channel*>(events_[static_cast<size_t>(i)].data.ptr);
            channel->setRevents(fromEpollEvents(events_[static_cast<size_t>(i)].events));
            activeChannels->push_back(channel);
        }
    }

    void update(int operation, Channel* channel) {
        struct epoll_event ev{};
        ev.events = toEpollEvents(channel->events());
        ev.data.ptr = channel;
        if (::epoll_ctl(epollFd_.get(), operation, channel->fd(), &ev) < 0) {
            if (operation != EPOLL_CTL_DEL) {
                throw std::runtime_error("epoll_ctl failed: " +
                                         std::string(std::strerror(errno)));
            }
        }
    }

    UniqueFd epollFd_;
    std::vector<struct epoll_event> events_;
};

bool Poller::hasChannel(Channel* channel) const {
    auto it = channels_.find(channel->fd());
    return it != channels_.end() && it->second == channel;
}

std::unique_ptr<Poller> Poller::createDefaultPoller(EventLoop* loop) {
    return std::make_unique<EpollPoller>(loop);
}

}  // namespace net

#endif  // __linux__
