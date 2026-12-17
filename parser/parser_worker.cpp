#include "../common/process.h"
#include "../common/options.h"
#include "../common/scheduling.h"
#include <chrono>
#include <iostream>
#include <unistd.h>

static int parse(bool pipeline)
{
    if (!pipeline) {
        std::cout << "Parser worker PID " << getpid() << ", future task: parse log entries and apply filters\n";
        return 0;
    }
    const Options config;
    nonblocking(STDOUT_FILENO);
    using Clock = std::chrono::steady_clock;
    std::vector<Job> jobs;
    std::vector<std::string> lines;
    auto last = Clock::now();
    size_t id = 0;

    auto dispatch = [&] {
        if (jobs.empty()) return;
        Policy policy = config.parser == "sjf" ? Policy::sjf : Policy::priority;
        // All records in this bounded window are eligible at dispatch time.
        auto result = schedule(jobs, policy);
        for (const Slice& slice : result.trace) write_all(STDOUT_FILENO, lines[slice.id - 1]);
        jobs.clear();
        lines.clear();
    };
    read_lines(STDIN_FILENO, [&](const std::string& line) {
        auto raw = decode(line, 3);
        check(!raw[0].empty() && !raw[1].empty() && !raw[2].empty(), "empty raw field");
        // Assign IDs in arrival order before changing the order of parsing.
        raw[0] += "-" + std::to_string(++id);
        if (config.parser == "fifo") {
            write_all(STDOUT_FILENO, encode(raw));
            return;
        }
        lines.push_back(encode(raw));
        jobs.push_back({static_cast<int>(lines.size()), 0, static_cast<int>(raw[2].size()),
                        severity_rank(raw[2])});
        last = Clock::now();
        if (jobs.size() == 16) dispatch();
    }, [&] {
        if (!jobs.empty() && Clock::now() - last >= std::chrono::milliseconds(20)) dispatch();
    });
    dispatch();
    return 0;
}

int main(int argc, char** argv)
{
    return run_stage(argc, argv, parse);
}
