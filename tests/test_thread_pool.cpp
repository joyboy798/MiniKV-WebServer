#include <atomic>
#include <cassert>
#include <iostream>
#include <vector>

#include "base/ThreadPool.h"

int main() {
    base::ThreadPool pool(4);
    assert(pool.threadCount() == 4);

    std::vector<std::future<int>> futures;
    for (int i = 0; i < 100; ++i) {
        futures.push_back(pool.submit([i]() { return i * i; }));
    }
    for (int i = 0; i < 100; ++i) {
        assert(futures[static_cast<size_t>(i)].get() == i * i);
    }

    std::atomic<int> counter{0};
    for (int i = 0; i < 200; ++i) {
        pool.post([&counter]() { counter.fetch_add(1, std::memory_order_relaxed); });
    }
    pool.shutdown();
    assert(counter.load() == 200);

    std::cout << "[PASS] test_thread_pool\n";
    return 0;
}
