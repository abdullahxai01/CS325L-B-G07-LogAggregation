#include "../common/scheduling.h"
#include "../common/options.h"
#include "../module3-242788/cache.h"
#include <cassert>
#include <iostream>
#include <stdexcept>

template<class Action>
static void invalid(Action action)
{
    try { action(); }
    catch (const std::invalid_argument&) { return; }
    assert(false);
}

static void verify(const Schedule& result, std::vector<int> ids, std::vector<int> waits)
{
    assert(result.trace.size() == ids.size() && result.jobs.size() == waits.size());
    long long time = 0;
    for (size_t i = 0; i < ids.size(); ++i) {
        auto slice = result.trace[i];
        assert(slice.id == ids[i] && slice.start == time && slice.end > time);
        time = slice.end;
    }
    double sum = 0;
    for (size_t i = 0; i < waits.size(); ++i) {
        auto job = result.jobs[i];
        assert(job.remaining == 0 && job.waiting == waits[i]);
        assert(job.turnaround == job.burst + waits[i]);
        assert(job.completion == job.arrival + job.turnaround);
        sum += waits[i];
    }
    assert(result.average_wait == sum / waits.size());
}

int main()
{
    const std::vector<Job> jobs{{1,0,5,3},{2,1,3,3},{3,2,1,2},{4,2,2,1}};
    verify(schedule(jobs, Policy::fcfs), {1,2,3,4}, {0,4,6,7});
    verify(schedule(jobs, Policy::sjf), {1,3,4,2}, {0,7,3,4});
    verify(schedule(jobs, Policy::priority), {1,4,3,2}, {0,7,5,3});
    auto rr = schedule(jobs, Policy::rr, 2);
    verify(rr, {1,2,3,4,1,2,1}, {6,6,2,3});
    int left[] = {3,1,0,0,1,0,0};
    for (size_t i = 0; i < rr.trace.size(); ++i) {
        assert(rr.trace[i].remaining == left[i]);
        assert(rr.trace[i].end - rr.trace[i].start <= 2);
    }
    for (auto policy : {Policy::fcfs, Policy::rr, Policy::sjf, Policy::priority}) {
        assert(schedule({}, policy).average_wait == 0);
        verify(schedule({{5,3,1,2}}, policy), {0,5}, {0});
        verify(schedule({{9,7,1,3},{3,1,2,1},{2,1,2,1}}, policy),
               {0,3,2,0,9}, {0,0,2});
    }
    invalid([&] { schedule(jobs, Policy::rr, 0); });
    invalid([&] { schedule(jobs, Policy::rr, -2); });
    for (Job bad : std::vector<Job>{{1,-1,2,2},{1,0,0,2},{1,0,-1,2},{1,0,2,0},{1,0,2,6},{0,0,2,1}})
        invalid([&] { schedule({bad}, Policy::sjf); });
    invalid([&] { schedule({jobs[0],jobs[0]}, Policy::fcfs); });
    for (auto text : {"", "-1", "0", "3x", " 3", "1.5", "99999999999999"})
        invalid([&] { positive(text); });
    std::cout << "PASS scheduling traces, arrivals, RR boundaries, remaining time, ties, idle, formulas and invalid jobs\n";

    for (auto p : {Replacement::fifo, Replacement::lru}) {
        const bool lru = p == Replacement::lru;
        invalid([&] { ArchiveCache cache(p, 0); });
        invalid([&] { ArchiveCache cache(p, -1); });
        ArchiveCache cache(p, 3);
        assert(cache.stats().rate() == 0);
        for (std::string key : {"A","B","C","A","D","A"}) {
            if (!cache.lookup(key)) cache.insert(key, key);
            assert(cache.size() <= 3);
        }
        auto s = cache.stats();
        assert(s.lookups == 6 && s.hits == (lru ? 2u : 1u));
        assert(s.misses == 6 - s.hits && s.evictions == (lru ? 1u : 2u));
        assert(s.rate() == 100.0 * s.hits / 6);
        assert(cache.lookup("A") && cache.lookup("C") && cache.lookup("D") && !cache.lookup("B"));
        ArchiveCache duplicate(p, 2);
        duplicate.insert("A", "old");
        duplicate.insert("B", "other");
        duplicate.insert("A", "new");
        assert(duplicate.size() == 2 && duplicate.stats().evictions == 0);
        assert(duplicate.lookup("A") == "new");
        duplicate.insert("C", "third");
        assert(duplicate.lookup("A").has_value() == lru);
        assert(duplicate.lookup("B").has_value() != lru);
    }
    std::cout << "PASS FIFO/LRU eviction, recency, duplicate keys, capacity and accounting\n";
}
