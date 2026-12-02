#ifndef __linux__

#include "net/Poller.h"

#include <poll.h>

#include <cassert>
#include <cerrno>
#include <vector>

#include "net/Channel.h"

namespace net {

namespace {
short toPollEvents(int channelEvents) {
    short ev = 0;
    if (channelEvents & Channel::kReadEvent) {
        ev |= POLLIN | POLLPRI;
    }
    if (channelEvents & Channel::kWriteEvent) {
        ev |= POLLOUT;
    }
    return ev;
}
}  // namespace

/// POSIX poll(2) fallback Poller for macOS / non-Linux development & testing.
class PollPoller : public Poller {
public:
    explicit PollPoller(EventLoop* loop) : Poller(loop) {}

    void poll(int timeoutMs, ChannelList* activeChannels) override {
        int numEvents = ::poll(pollfds_.data(), static_cast<nfds_t>(pollfds_.size()), timeoutMs);
        if (numEvents > 0) {
            fillActiveChannels(numEvents, activeChannels);
        }
    }

    void updateChannel(Channel* channel) override {
        if (channel->index() < 0) {
            assert(channels_.find(channel->fd()) == channels_.end());
            struct pollfd pfd{};
            pfd.fd = channel->fd();
            pfd.events = toPollEvents(channel->events());
            pfd.revents = 0;
            pollfds_.push_back(pfd);
            channel->setIndex(static_cast<int>(pollfds_.size()) - 1);
            channels_[channel->fd()] = channel;
        } else {
            assert(channels_.find(channel->fd()) != channels_.end());
            const size_t idx = static_cast<size_t>(channel->index());
            assert(idx < pollfds_.size());
            struct pollfd& pfd = pollfds_[idx];
            pfd.fd = channel->isNoneEvent() ? -channel->fd() - 1 : channel->fd();
            pfd.events = toPollEvents(channel->events());
            pfd.revents = 0;
        }
    }

    void removeChannel(Channel* channel) override {
        assert(channels_.find(channel->fd()) != channels_.end());
        assert(channel->isNoneEvent());
        const size_t idx = static_cast<size_t>(channel->index());
        assert(idx < pollfds_.size());
        channels_.erase(channel->fd());
        if (idx != pollfds_.size() - 1) {
            int lastFd = pollfds_.back().fd;
            if (lastFd < 0) {
                lastFd = -lastFd - 1;
            }
            pollfds_[idx] = pollfds_.back();
            channels_[lastFd]->setIndex(static_cast<int>(idx));
        }
        pollfds_.pop_back();
        channel->setIndex(-1);
    }

private:
    void fillActiveChannels(int numEvents, ChannelList* activeChannels) const {
        for (const auto& pfd : pollfds_) {
            if (numEvents <= 0) {
                break;
            }
            if (pfd.revents > 0) {
                --numEvents;
                auto it = channels_.find(pfd.fd);
                assert(it != channels_.end());
                Channel* channel = it->second;
                channel->setRevents(pfd.revents);
                activeChannels->push_back(channel);
            }
        }
    }

    std::vector<struct pollfd> pollfds_;
};

bool Poller::hasChannel(Channel* channel) const {
    auto it = channels_.find(channel->fd());
    return it != channels_.end() && it->second == channel;
}

std::unique_ptr<Poller> Poller::createDefaultPoller(EventLoop* loop) {
    return std::make_unique<PollPoller>(loop);
}

}  // namespace net

#endif  // !__linux__
