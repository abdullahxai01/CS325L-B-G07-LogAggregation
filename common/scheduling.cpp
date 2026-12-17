#include "scheduling.h"
#include <algorithm>
#include <deque>
#include <numeric>
#include <set>
#include <stdexcept>

const char* severity_name(int rank)
{
    static const char* names[] = {"CRITICAL", "ERROR", "WARN", "INFO", "UNKNOWN"};
    if (rank < 1 || rank > 5) throw std::invalid_argument("priority must be 1..5");
    return names[rank - 1];
}

int severity_rank(const std::string& message)
{
    auto token = message.substr(0, message.find(' '));
    for (int rank = 1; rank <= 4; ++rank)
        if (token == severity_name(rank)) return rank;
    return 5;
}

Schedule schedule(const std::vector<Job>& input, Policy policy, int quantum)
{
    if (quantum <= 0) throw std::invalid_argument("quantum must be positive");
    Schedule result;
    result.jobs = input;
    auto& jobs = result.jobs;
    std::set<int> ids;
    std::vector<size_t> order(jobs.size());
    std::iota(order.begin(), order.end(), 0);
    for (auto& job : jobs) {
        if (job.id <= 0 || !ids.insert(job.id).second || job.arrival < 0 ||
            job.burst <= 0 || job.priority < 1 || job.priority > 5)
            throw std::invalid_argument("invalid job or duplicate ID");
        job.remaining = job.burst;
    }
    // Stable arrival order also breaks ties in the ready queue.
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        return jobs[a].arrival < jobs[b].arrival;
    });
    std::deque<size_t> ready;
    long long now = 0;
    size_t next = 0;
    auto admit = [&] {
        while (next < order.size() && jobs[order[next]].arrival <= now)
            ready.push_back(order[next++]);
    };
    while (next < order.size() || !ready.empty()) {
        if (ready.empty()) {
            int arrival = jobs[order[next]].arrival;
            if (now < arrival) result.trace.push_back({0, now, arrival, 0});
            now = arrival;
            admit();
        }
        auto chosen = ready.begin();
        if (policy == Policy::sjf || policy == Policy::priority) {
            chosen = std::min_element(ready.begin(), ready.end(), [&](size_t a, size_t b) {
                return policy == Policy::sjf ? jobs[a].burst < jobs[b].burst
                                             : jobs[a].priority < jobs[b].priority;
            });
        }
        size_t index = *chosen;
        ready.erase(chosen);
        Job& job = jobs[index];
        long long duration = job.remaining;
        if (policy == Policy::rr) duration = std::min<long long>(duration, quantum);
        job.remaining -= duration;
        result.trace.push_back({job.id, now, now + duration, job.remaining});
        now += duration;
        // Include arrivals at the boundary before requeuing the expired turn.
        admit();
        if (job.remaining) {
            ready.push_back(index);
        } else {
            job.completion = now;
            job.turnaround = now - job.arrival;
            job.waiting = job.turnaround - job.burst;
            result.average_wait += job.waiting;
        }
    }
    if (!jobs.empty()) result.average_wait /= jobs.size();
    return result;
}
