#include "pause.h"
#include "queue.h"
#include <algorithm>
#include <mutex>
#include <stdexcept>

using Lock = std::lock_guard<PosixMutex>;

QueueStats RecordQueue::stats()
{
    Lock lock(mutex);
    return state;
}

void RecordQueue::push(std::string line)
{
    if (!slots.try_wait()) {
        {
            Lock lock(mutex);
            ++state.full_waits;
        }
        while (!slots.timed_wait()) {
            auto current = stats();
            if (current.cancelled || current.eof) throw std::runtime_error("handoff stopped");
        }
    }

    // The slot is reserved. String swap cannot allocate or throw.
    try {
        Lock lock(mutex);
        if (state.cancelled || state.eof) throw std::runtime_error("handoff stopped");
        data[state.inserted % capacity].swap(line);
        ++state.inserted;
        ++state.queued;
        pipeline::snapshot(state.queued);
        state.peak = std::max(state.peak, state.queued);
    } catch (...) {
        slots.post();
        throw;
    }
    try {
        records.post();
    } catch (...) {
        // No permit was published, so the consumer cannot reach this tail.
        {
            Lock lock(mutex);
            --state.inserted;
            --state.queued;
            pipeline::snapshot(state.queued);
        }
        slots.post();
        throw;
    }
}

bool RecordQueue::pop(std::string& line, const std::function<void()>& service)
{
    for (;;) {
        if (service) service();
        {
            Lock lock(mutex);
            if (state.cancelled || (state.eof && !state.queued)) return false;
            if (!state.queued) ++state.empty_waits;
        }
        if (records.timed_wait()) break;
    }
    bool stopped;
    try {
        Lock lock(mutex);
        stopped = state.cancelled;
        if (!stopped) {
            data[state.removed % capacity].swap(line);
            ++state.removed;
            --state.queued;
            pipeline::snapshot(state.queued);
        }
    } catch (...) {
        records.post();
        throw;
    }
    if (stopped) {
        records.post();
        return false;
    }
    try {
        slots.post();
    } catch (...) {
        // The producer cannot reuse this cell until its slot is published.
        {
            Lock lock(mutex);
            --state.removed;
            ++state.queued;
            pipeline::snapshot(state.queued);
            data[state.removed % capacity].swap(line);
        }
        records.post();
        throw;
    }
    return true;
}

void RecordQueue::complete()
{
    Lock lock(mutex);
    ++state.processed;
}

void RecordQueue::close()
{
    Lock lock(mutex);
    state.eof = true;
}

void RecordQueue::cancel()
{
    Lock lock(mutex);
    state.cancelled = true;
}

Permits RecordQueue::verify_permits()
{
    auto current = stats();
    Permits permits{records.value(), slots.value()};
    if (permits.records != static_cast<int>(current.queued) ||
        permits.slots != static_cast<int>(capacity - current.queued) ||
        current.inserted != current.removed + current.queued ||
        current.processed > current.removed || current.peak > capacity)
        throw std::runtime_error("inconsistent queue permits");
    return permits;
}
