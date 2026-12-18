#include "../common/scheduling.h"
#include "../module3-242788/cache.h"
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>

// Fixed unsigned arithmetic keeps workload prefixes identical across runs.
struct Generator {
    uint32_t state;
    int next(int limit)
    {
        state = 1664525u * state + 1013904223u;
        return (state >> 8) % limit;
    }
};

static std::vector<Job> workload(int count)
{
    Generator gen{701};
    std::vector<Job> jobs;
    int arrival = 0;
    for (int i = 1; i <= count; ++i) {
        if (i > 1) arrival += gen.next(4);
        jobs.push_back({i, arrival, 1 + gen.next(10), 1 + gen.next(5)});
    }
    return jobs;
}

static std::vector<std::string> references(int count)
{
    Generator gen{702};
    std::vector<std::string> keys;
    for (int i = 0; i < count; ++i) {
        // Frequent reuse of 24 hot keys mixed with a larger cold set.
        int key = gen.next(5) ? gen.next(24) : 24 + gen.next(256);
        keys.push_back(std::to_string(key));
    }
    return keys;
}

static CacheStats replay(Replacement policy, int capacity,
                         const std::vector<std::string>& keys, bool trace = false)
{
    ArchiveCache cache(policy, capacity);
    for (const auto& key : keys) {
        bool hit = cache.lookup(key).has_value();
        if (!hit) cache.insert(key, key);
        if (trace) std::cout << " " << key << (hit ? ":hit" : ":miss");
    }
    return cache.stats();
}

static void examples()
{
    const std::vector<Job> jobs{{1,0,5,3}, {2,1,3,3}, {3,2,1,2}, {4,2,2,1}};
    for (Policy policy : {Policy::fcfs, Policy::rr, Policy::sjf, Policy::priority}) {
        const char* names[] = {"FCFS", "RR", "SJF", "Priority"};
        auto result = schedule(jobs, policy, 2);
        std::cout << names[static_cast<int>(policy)];
        for (auto slice : result.trace)
            std::cout << " J" << slice.id << "[" << slice.start << "," << slice.end << ")";
        std::cout << " waits";
        for (auto job : result.jobs) std::cout << " " << job.waiting;
        std::cout << " mean=" << result.average_wait << " simulated ms\n";
    }
    for (auto policy : {Replacement::fifo, Replacement::lru}) {
        std::cout << (policy == Replacement::fifo ? "FIFO" : "LRU");
        auto stats = replay(policy, 3, {"A","B","C","A","D","A"}, true);
        std::cout << " hits=" << stats.hits << " evictions=" << stats.evictions << '\n';
    }
}

static std::ofstream output(const char* path)
{
    std::ofstream file;
    file.exceptions(std::ios::failbit | std::ios::badbit);
    file.open(path);
    file << std::fixed << std::setprecision(4);
    return file;
}

int main()
try {
    examples();
    constexpr int quantum = 2, capacity = 64;
    auto collector = output("experiments/collector_results.csv");
    auto parser = output("experiments/parser_results.csv");
    auto storage = output("experiments/storage_results.csv");
    collector << "jobs,fcfs_avg_wait_ms,rr_avg_wait_ms,quantum_ms\n";
    parser << "jobs,sjf_avg_wait_ms,priority_avg_wait_ms\n";
    storage << "lookups,capacity,fifo_hits,fifo_misses,fifo_hit_rate,lru_hits,lru_misses,lru_hit_rate\n";
    for (int count : {10, 20, 50, 100, 200}) {
        const auto jobs = workload(count);
        collector << count << ',' << schedule(jobs, Policy::fcfs).average_wait << ','
                  << schedule(jobs, Policy::rr, quantum).average_wait << ',' << quantum << '\n';
        parser << count << ',' << schedule(jobs, Policy::sjf).average_wait << ','
               << schedule(jobs, Policy::priority).average_wait << '\n';
    }
    for (int count : {100, 500, 1000, 5000, 10000}) {
        const auto keys = references(count);
        storage << count << ',' << capacity;
        for (auto policy : {Replacement::fifo, Replacement::lru}) {
            auto stats = replay(policy, capacity, keys);
            storage << ',' << stats.hits << ',' << stats.misses << ',' << stats.rate();
        }
        storage << '\n';
    }
    collector.close();
    parser.close();
    storage.close();
} catch (const std::exception& error) {
    std::cerr << "Experiment failed: " << error.what() << '\n';
    return 1;
}
