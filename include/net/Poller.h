#pragma once

#include <memory>
#include <unordered_map>
#include <vector>

namespace net {

class Channel;
class EventLoop;

/// Abstract I/O multiplexing interface (EpollPoller on Linux, PollPoller on macOS/POSIX).
class Poller {
public:
    using ChannelList = std::vector<Channel*>;

    explicit Poller(EventLoop* loop) : ownerLoop_(loop) {}
    virtual ~Poller() = default;

    Poller(const Poller&) = delete;
    Poller& operator=(const Poller&) = delete;

    virtual void poll(int timeoutMs, ChannelList* activeChannels) = 0;
    virtual void updateChannel(Channel* channel) = 0;
    virtual void removeChannel(Channel* channel) = 0;

    bool hasChannel(Channel* channel) const;

    static std::unique_ptr<Poller> createDefaultPoller(EventLoop* loop);

protected:
    using ChannelMap = std::unordered_map<int, Channel*>;
    ChannelMap channels_;
    EventLoop* ownerLoop_;
};

}  // namespace net
