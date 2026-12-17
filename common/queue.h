#pragma once
#include "sync.h"
#include <array>
#include <functional>
#include <string>

struct Permits { int records, slots; };

struct QueueStats {
    size_t queued = 0, peak = 0, full_waits = 0, empty_waits = 0;
    size_t inserted = 0, removed = 0, processed = 0;
    bool eof = false, cancelled = false;
};

// One producer and one consumer per parent. No special record is reserved
// for EOF. Closing the producer leaves every queued record available.
class RecordQueue {
public:
    static constexpr size_t capacity = 32;
    void push(std::string line);
    bool pop(std::string& line, const std::function<void()>& service = {});
    void complete();
    void close();
    void cancel();
    QueueStats stats();
    Permits verify_permits(); // Only before starting or after joining both threads.

private:
    PosixMutex mutex;
    Semaphore records{0};
    Semaphore slots{capacity};
    std::array<std::string, capacity> data;
    QueueStats state;
};
