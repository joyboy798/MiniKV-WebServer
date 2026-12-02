#include "kv/KvStore.h"

#include <mutex>

namespace kv {

void KvStore::set(std::string key, std::string value, uint64_t ttlMs) {
    Shard& shard = shards_[shardIndex(key)];
    Entry entry;
    entry.value = std::move(value);
    if (ttlMs > 0) {
        entry.hasExpiry = true;
        entry.expiresAt = Clock::now() + std::chrono::milliseconds(ttlMs);
    }
    std::unique_lock<std::shared_mutex> lock(shard.mutex);
    shard.map.insert_or_assign(std::move(key), std::move(entry));
}

std::optional<std::string> KvStore::get(const std::string& key) {
    Shard& shard = shards_[shardIndex(key)];
    {
        std::shared_lock<std::shared_mutex> lock(shard.mutex);
        auto it = shard.map.find(key);
        if (it == shard.map.end()) {
            return std::nullopt;
        }
        if (!it->second.hasExpiry || Clock::now() < it->second.expiresAt) {
            return it->second.value;
        }
    }
    // Lazy expiration: upgrade to unique_lock and remove expired entry
    std::unique_lock<std::shared_mutex> lock(shard.mutex);
    auto it = shard.map.find(key);
    if (it != shard.map.end() && it->second.hasExpiry && Clock::now() >= it->second.expiresAt) {
        shard.map.erase(it);
    }
    return std::nullopt;
}

bool KvStore::del(const std::string& key) {
    Shard& shard = shards_[shardIndex(key)];
    std::unique_lock<std::shared_mutex> lock(shard.mutex);
    return shard.map.erase(key) > 0;
}

size_t KvStore::size() const {
    size_t total = 0;
    for (const auto& shard : shards_) {
        std::shared_lock<std::shared_mutex> lock(shard.mutex);
        total += shard.map.size();
    }
    return total;
}

}  // namespace kv
