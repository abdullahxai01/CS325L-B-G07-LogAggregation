#pragma once
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <new>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace pipeline {
// A tiny shared page survives exec through an inherited Linux memfd.
// No lock can be held against the launcher by a suspended thread.
struct Shared {
    std::atomic<long long> pausedNs{0};
    std::atomic<int> workers[3]{};
    std::atomic<int> queued[3]{};
    std::atomic<bool> shutdown{false};
};
static_assert(std::atomic<long long>::is_always_lock_free && std::atomic<int>::is_always_lock_free &&
              std::atomic<bool>::is_always_lock_free);
inline Shared* shared = nullptr;
inline int slot = -1;

inline bool attach(int fd, bool create)
{
    struct stat info{};
    if (fd < 3 || fstat(fd,&info) || info.st_size != sizeof(Shared)) return false;
    auto page = mmap(nullptr,sizeof(Shared),PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    if (page == MAP_FAILED) return false;
    shared = create ? new(page) Shared{} : static_cast<Shared*>(page);
    return true;
}

struct ActiveClock {
    using Clock = std::chrono::steady_clock;
    using time_point = Clock::time_point;
    static time_point now()
    {
        auto time = Clock::now();
        return shared ? time - std::chrono::nanoseconds(shared->pausedNs.load()) : time;
    }
};

inline void snapshot(int count)
{
    if (shared && slot >= 0) shared->queued[slot] = count;
}
}
