#include "../common/options.h"
#include "../common/process.h"
#include "cache.h"
#include "../common/dashboard.h"
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <iostream>
#include <unistd.h>

static bool flush_archive(FILE* archive, size_t stored)
{
    // First move stdio buffers into the kernel, then sync the file to disk.
    int result;
    do {
        result = std::fflush(archive);
    } while (result != 0 && errno == EINTR);
    if (result == 0) {
        do {
            result = fsync(fileno(archive));
        } while (result < 0 && errno == EINTR);
    }
    if (result != 0 || std::ferror(archive)) {
        std::perror("Storage flush failed");
        return false;
    }
    std::cout << "Storage flushed=" << stored << std::endl;
    return true;
}

static int store(bool pipeline)
{
    if (!pipeline) return run_worker("Storage", "storage_worker");
    Options config;
    ArchiveCache cache(config.cache == "lru" ? Replacement::lru : Replacement::fifo, config.capacity);
    Channels pipe;
    pipe.connect("parsed_logs", "pipeline_status");
    int fd = open("archive.log", O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    FILE* archive = fd < 0 ? nullptr : fdopen(fd, "w");
    if (!archive) {
        if (fd >= 0) close(fd);
        write_all(pipe.output, encode({"0", "0", "archive open failed"}));
        return 1;
    }
    size_t stored = 0;
    dashboard::Sample alerts, counts;
    alerts.initial = 4;
    auto report = [&](bool final) {
        if (!dashboard::enabled()) return;
        auto info = cache.stats();
        auto line = "cache " + std::to_string(stored) + " " + std::to_string(cache.size()) +
                    " " + std::to_string(info.hits) + " " + std::to_string(info.misses) +
                    " " + std::to_string(info.evictions);
        if (final) dprintf(1, "%s\n", line.c_str());
        else dashboard::send(line);
    };
    bool failed = false;
    std::string summary;
    std::string previous_id;
    auto flush = [&] {
        if (!signals::flush) return;
        signals::flush = 0;
        bool ok = flush_archive(archive, stored);
        if (!ok) failed = true;
        if (dashboard::enabled()) dprintf(1, "flush %s %zu\n", ok ? "ok" : "failed", stored);
    };
    int result = run_worker("Storage", "storage_worker", [&](const std::string& line) {
        if (line.rfind("@filtered|", 0) != 0) {
            auto record = decode(line, 4);
            if (record[2] == "CRITICAL") {
                // Context is optional. The Archive thread may still be behind.
                auto context = cache.lookup(previous_id);
                if (alerts.due()) dashboard::send("alert " + line);
                if (context && !dashboard::enabled()) {
                    auto prior = decode(*context, 4);
                    dprintf(STDOUT_FILENO, "Alert context previous_id=%s severity=%s\n",
                            prior[0].c_str(), prior[2].c_str());
                }
                if (!dashboard::enabled()) std::fprintf(stderr, "ALERT CRITICAL id=%s timestamp=%s message=%s\n",
                             record[0].c_str(), record[1].c_str(), record[3].c_str());
            }
            previous_id = record[0];
        }
        return line;
    }, [&](const std::string& line) {
        check(summary.empty(), "record after filter summary");
        if (line.rfind("@filtered|", 0) == 0) {
            summary = line + '\n';
            return;
        }
        check(std::fputs((line + '\n').c_str(), archive) >= 0, "archive write failed");
        ++stored;
        cache.insert(decode(line, 4)[0], line);
        if (counts.due()) report(false);
    }, &pipe, flush);
    if (!flush_archive(archive, stored)) failed = true;
    if (std::fclose(archive) != 0 || failed) result = 1;
    std::cout << "Storage cache size=" << cache.size() << " capacity=" << cache.capacity << std::endl;
    report(true);
    auto stats = cache.stats();
    std::cout << "Cache lookups=" << stats.lookups << " hits=" << stats.hits
              << " misses=" << stats.misses << " evictions=" << stats.evictions
              << " hit_rate=" << stats.rate() << "%" << std::endl;
    if (!summary.empty()) write_all(pipe.output, summary);
    write_all(pipe.output, encode({"0", std::to_string(stored), result ? "storage failed" : "none"}));
    return result;
}

int main(int argc, char** argv)
{
    return run_stage(argc, argv, store, SIGUSR2);
}
