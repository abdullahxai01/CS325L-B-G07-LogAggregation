#pragma once
#include "../common/sync.h"
#include <list>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

enum class Replacement { fifo, lru };

struct CacheStats {
    size_t lookups = 0, hits = 0, misses = 0, evictions = 0;
    double rate() const { return lookups ? 100.0 * hits / lookups : 0.0; }
};

// Front is the eviction candidate. Linear search keeps the small lab cache simple.
class ArchiveCache {
    struct Entry { std::string id, line; };
    PosixMutex mutex;
    const Replacement policy;
    std::list<Entry> entries;
    CacheStats counters;

    void touch(std::list<Entry>::iterator item)
    {
        if (policy == Replacement::lru) entries.splice(entries.end(), entries, item);
    }

public:
    const int capacity;
    explicit ArchiveCache(Replacement mode = Replacement::fifo, int limit = 64)
        : policy(mode), capacity(limit)
    {
        if (limit <= 0) throw std::invalid_argument("cache capacity must be positive");
    }

    void insert(std::string id, std::string line)
    {
        std::lock_guard<PosixMutex> lock(mutex);
        for (auto it = entries.begin(); it != entries.end(); ++it) {
            if (it->id == id) {
                it->line = std::move(line);
                touch(it);
                return;
            }
        }
        if (entries.size() == static_cast<size_t>(capacity)) {
            entries.pop_front();
            ++counters.evictions;
        }
        entries.push_back({std::move(id), std::move(line)});
    }

    std::optional<std::string> lookup(const std::string& id)
    {
        std::lock_guard<PosixMutex> lock(mutex);
        ++counters.lookups;
        for (auto it = entries.begin(); it != entries.end(); ++it) {
            if (it->id == id) {
                ++counters.hits;
                touch(it);
                return it->line;
            }
        }
        ++counters.misses;
        return std::nullopt;
    }

    size_t size()
    {
        std::lock_guard<PosixMutex> lock(mutex);
        return entries.size();
    }

    CacheStats stats()
    {
        std::lock_guard<PosixMutex> lock(mutex);
        return counters;
    }
};
