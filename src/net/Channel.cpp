#include "net/Channel.h"

#include <poll.h>

#include "net/EventLoop.h"

namespace net {

void Channel::update() {
    loop_->updateChannel(this);
}

void Channel::remove() {
    loop_->removeChannel(this);
}

void Channel::handleEvent() {
    if (tied_) {
        std::shared_ptr<void> guard = tie_.lock();
        if (guard) {
            handleEventWithGuard();
        }
    } else {
        handleEventWithGuard();
    }
}

void Channel::handleEventWithGuard() {
    // Peer closed without reading/writing: POLLHUP without POLLIN
    if ((revents_ & POLLHUP) && !(revents_ & POLLIN)) {
        if (closeCallback_) {
            closeCallback_();
        }
    }
    if (revents_ & (POLLERR | POLLNVAL)) {
        if (errorCallback_) {
            errorCallback_();
        }
    }
#ifdef POLLRDHUP
    if (revents_ & (POLLIN | POLLPRI | POLLRDHUP)) {
#else
    if (revents_ & (POLLIN | POLLPRI)) {
#endif
        if (readCallback_) {
            readCallback_();
        }
    }
    if (revents_ & POLLOUT) {
        if (writeCallback_) {
            writeCallback_();
        }
    }
}

}  // namespace net
