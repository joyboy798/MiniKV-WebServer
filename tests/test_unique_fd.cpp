#include <cassert>
#include <cerrno>
#include <fcntl.h>
#include <iostream>
#include <unistd.h>
#include <utility>

#include "net/UniqueFd.h"

namespace {

bool isFdOpen(int fd) {
    return ::fcntl(fd, F_GETFD) != -1 || errno != EBADF;
}

void testDefaultAndCloseOnScopeExit() {
    net::UniqueFd empty;
    assert(!empty.valid());
    assert(!static_cast<bool>(empty));
    assert(empty.get() == -1);

    int fds[2] = {-1, -1};
    assert(::pipe(fds) == 0);
    int rfd = fds[0];
    int wfd = fds[1];

    {
        net::UniqueFd readGuard(rfd);
        net::UniqueFd writeGuard(wfd);
        assert(readGuard.valid());
        assert(writeGuard.valid());
        assert(isFdOpen(rfd));
        assert(isFdOpen(wfd));
    }

    assert(!isFdOpen(rfd));
    assert(!isFdOpen(wfd));
}

void testMoveSemantics() {
    int fds[2] = {-1, -1};
    assert(::pipe(fds) == 0);

    net::UniqueFd a(fds[0]);
    net::UniqueFd b(std::move(a));
    assert(!a.valid());
    assert(a.get() == -1);
    assert(b.get() == fds[0]);
    assert(isFdOpen(fds[0]));

    net::UniqueFd c(fds[1]);
    c = std::move(b);
    assert(!b.valid());
    assert(c.get() == fds[0]);
    assert(isFdOpen(fds[0]));
    assert(!isFdOpen(fds[1]));  // old c fd was closed on move-assign
}

void testReleaseResetAndSelfMove() {
    int fds[2] = {-1, -1};
    assert(::pipe(fds) == 0);

    net::UniqueFd r(fds[0]);
    net::UniqueFd w(fds[1]);

    // Self-move should be a safe no-op
    auto* ptr = &r;
    r = std::move(*ptr);
    assert(r.get() == fds[0]);
    assert(isFdOpen(fds[0]));

    // reset with same fd should not close it
    r.reset(fds[0]);
    assert(isFdOpen(fds[0]));

    // release transfers ownership out without closing
    int raw = r.release();
    assert(raw == fds[0]);
    assert(!r.valid());
    assert(isFdOpen(raw));
    ::close(raw);
    assert(!isFdOpen(raw));
}

}  // namespace

int main() {
    testDefaultAndCloseOnScopeExit();
    testMoveSemantics();
    testReleaseResetAndSelfMove();
    std::cout << "[PASS] test_unique_fd\n";
    return 0;
}
