#include "../common/process.h"
#include "../common/scheduling.h"
#include <cstdlib>
#include "../common/dashboard.h"
#include <fstream>
#include <iostream>
#include <set>

using Filter = std::set<std::string>;
static const Filter all{"INFO", "WARN", "ERROR", "CRITICAL", "UNKNOWN"};

static bool load_filter(Filter& active)
{
    const char* path = std::getenv("B7_FILTER");
    if (!path) return false;
    std::ifstream file(path);
    Filter next;
    std::string word;
    while (file >> word) {
        if (!all.count(word)) return false;
        next.insert(word);
    }
    if (!file.eof() || file.bad() || next.empty()) return false;
    active = next; // Commit only after validating the whole file.
    return true;
}

static int parse(bool pipeline)
{
    if (!pipeline) return run_worker("Parser", "parser_worker");
    Filter active = all;
    if (!load_filter(active)) std::cerr << "Parser using default all-severity filter\n";
    Channels pipe;
    pipe.connect("raw_logs", "parsed_logs");
    size_t filtered = 0;
    dashboard::Sample preview, counts;
    preview.initial = 4;
    auto reload = [&] {
        if (!signals::reload) return;
        signals::reload = 0;
        if (load_filter(active)) std::cout << "Parser filter reloaded" << std::endl;
        else std::cerr << "Parser reload failed, retaining previous filter\n";
    };
    int result = run_worker("Parser", "parser_worker", [&](const std::string& line) {
        auto raw = decode(line, 3);
        auto severity = severity_name(severity_rank(raw[2]));
        auto parsed = encode({raw[0], raw[1], severity, raw[2]});
        parsed.pop_back(); // Queue entries omit the wire newline.
        if (preview.due()) dashboard::send("parsed " + parsed);
        return parsed;
    }, [&](const std::string& line) {
        auto record = decode(line, 4);
        if (active.count(record[2])) write_all(pipe.output, line + '\n');
        else ++filtered;
        if (counts.due()) dashboard::send("filtered " + std::to_string(filtered));
    }, &pipe, reload);
    // A two-field control line cannot be mistaken for a four-field log.
    if (filtered) write_all(pipe.output, encode({"@filtered", std::to_string(filtered)}));
    if (dashboard::enabled()) dprintf(1, "filtered %zu\n", filtered);
    std::cout << "Parser filtered=" << filtered << std::endl;
    return result;
}

int main(int argc, char** argv)
{
    return run_stage(argc, argv, parse, SIGUSR1);
}
