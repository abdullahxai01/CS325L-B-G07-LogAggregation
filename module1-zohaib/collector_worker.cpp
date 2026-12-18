#include "../common/pause.h"
#include "../common/process.h"
#include "../common/options.h"
#include <ctime>
#include <deque>
#include <fcntl.h>
#include <iostream>
#include <unistd.h>

struct Source {
    const char* id;
    int fd = -1;
    LineReader reader;
    explicit Source(const char* name) : id(name) {}
    ~Source() { if (fd >= 0) close(fd); }
};

static int collect(bool pipeline)
{
    if (!pipeline) {
        std::cout << "Collector worker PID " << getpid() << ", future task: collect logs from input sources\n";
        return 0;
    }
    const Options config;
    nonblocking(STDOUT_FILENO);
    Source a("A"), b("B");
    std::deque<Source*> ready{&a, &b};
    for (Source* source : ready) {
        const char* path = std::getenv(source == &a ? "B7_SOURCE_A" : "B7_SOURCE_B");
        check(path, "missing input path");
        source->fd = open(path, O_RDONLY | O_NONBLOCK);
        check(source->fd >= 0, std::string("cannot open ") + path);
    }

    // Both sources arrive at logical tick zero. One complete record costs one
    // tick. The unread file and reader buffer hold the remaining service.
    struct StopInput {};
    auto stop = [] { if (signals::stopping || (pipeline::shared && pipeline::shared->shutdown)) throw StopInput{}; };
    size_t accepted = 0;
    try {
        while (!ready.empty()) {
            Source* current = ready.front();
            ready.pop_front();
            int left = config.quantum;
            std::string message;
            while (current->reader.next(current->fd, message, stop)) {
                check(!message.empty(), "empty input record");
                write_all(STDOUT_FILENO, encode({current->id, std::to_string(std::time(nullptr)), message}));
                ++accepted;
                if (config.collector == "rr" && --left == 0) {
                    ready.push_back(current);
                    break;
                }
            }
        }
    } catch (const StopInput&) {
        std::cerr << "Collector stopped intake after " << accepted
                  << " records, remaining input unprocessed (unscanned)\n";
    }
    return 0;
}

int main(int argc, char** argv)
{
    return run_stage(argc, argv, collect);
}
