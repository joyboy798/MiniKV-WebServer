#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <unordered_map>

namespace kv {

/// Thread-safe sharded in-memory KV store with shared_mutex (RW lock) and optional TTL.
class KvStore {
public:
    static constexpr size_t kNumShards = 16;

    void set(std::string key, std::string value, uint64_t ttlMs = 0);
    std::optional<std::string> get(const std::string& key);
    bool del(const std::string& key);
    size_t size() const;

private:
    using Clock = std::chrono::steady_clock;

    struct Entry {
        std::string value;
        bool hasExpiry{false};
        Clock::time_point expiresAt{};
    };

    struct Shard {
        mutable std::shared_mutex mutex;
        std::unordered_map<std::string, Entry> map;
    };

    size_t shardIndex(const std::string& key) const noexcept {
        return std::hash<std::string>{}(key) % kNumShards;
    }

    std::array<Shard, kNumShards> shards_;
};

}  // namespace kv
