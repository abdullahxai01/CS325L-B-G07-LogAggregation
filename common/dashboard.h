#pragma once
#include <chrono>
#include <cstdlib>
#include <string>
#include <fcntl.h>
#include <limits.h>
#include <unistd.h>

// Best-effort snapshots only. A slow or absent display must never stall a queue.
namespace dashboard {
inline bool enabled()
{
    static const bool active = std::getenv("B7_DASHBOARD") != nullptr;
    return active;
}

inline void send(const std::string& message)
{
    static int fd = open("dashboard.pipe", O_WRONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return;
    // A single PIPE_BUF-sized write is atomic even with multiple writers.
    // Truncate only oversized previews and never split an escape pair.
    std::string frame = message;
    if (frame.size() >= PIPE_BUF) {
        frame.resize(PIPE_BUF - 4);
        while (frame.back() == '\\') frame.pop_back();
        frame += "...";
    }
    frame += '\n';
    auto written = write(fd, frame.data(), frame.size());
    (void)written; // Full pipe or disconnected reader: discard this preview.
}

// Called by a single thread per stream. Include small runs and limit bursts.
struct Sample {
    using Clock = std::chrono::steady_clock;
    Clock::time_point next{};
    int initial = 1;
    bool due()
    {
        if (!enabled()) return false;
        auto now = Clock::now();
        if (initial > 0) --initial;
        else if (now < next) return false;
        next = now + std::chrono::milliseconds(40);
        return true;
    }
};
}
