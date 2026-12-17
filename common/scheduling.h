#pragma once
#include <string>
#include <vector>

enum class Policy { fcfs, rr, sjf, priority };

struct Job {
    int id, arrival, burst, priority;
    long long remaining = 0, completion = 0, turnaround = 0, waiting = 0;
};

struct Slice {
    int id; // Zero is an idle interval.
    long long start, end, remaining;
};

struct Schedule {
    std::vector<Job> jobs;
    std::vector<Slice> trace;
    double average_wait = 0;
};

Schedule schedule(const std::vector<Job>& jobs, Policy policy, int quantum = 2);
int severity_rank(const std::string& message);
const char* severity_name(int rank);
