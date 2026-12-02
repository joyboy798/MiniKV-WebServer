#include <cassert>
#include <chrono>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "kv/KvStore.h"

int main() {
    kv::KvStore store;
    store.set("hello", "world");
    assert(store.get("hello") == "world");
    assert(store.size() == 1);

    assert(store.del("hello"));
    assert(!store.del("hello"));
    assert(!store.get("hello").has_value());

    // TTL expiration check
    store.set("temp", "123", 30);
    assert(store.get("temp") == "123");
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    assert(!store.get("temp").has_value());

    // Concurrent reads & writes across shards
    std::vector<std::thread> threads;
    for (int t = 0; t < 8; ++t) {
        threads.emplace_back([&store, t]() {
            for (int i = 0; i < 200; ++i) {
                std::string k = "k_" + std::to_string(t) + "_" + std::to_string(i);
                store.set(k, std::to_string(i));
                auto v = store.get(k);
                assert(v.has_value() && *v == std::to_string(i));
            }
        });
    }
    for (auto& th : threads) {
        th.join();
    }
    assert(store.size() == 1600);

    std::cout << "[PASS] test_kv_store\n";
    return 0;
}
