#include "../common/process.h"
#include <iostream>
#include <charconv>

static int collect(bool pipeline)
{
    if (!pipeline) return run_worker("Collector", "collector_worker");
    Channels pipe;
    pipe.connect("pipeline_status", "raw_logs");
    size_t sent = 0;
    int result = run_worker("Collector", "collector_worker", [&](const std::string& line) {
        decode(line, 3);
        return line;
    }, [&](const std::string& line) {
        write_all(pipe.output, line + '\n');
        ++sent;
    });
    // EOF propagates to Parser and Storage before the single final acknowledgement.
    pipe.finish_output();
    if (result) std::cerr << "Unexpected Collector worker failure, unprocessed input possible\n";
    size_t filtered = 0;
    bool received = false;
    read_lines(pipe.input, [&](const std::string& line) {
        if (line.rfind("@filtered|", 0) == 0) {
            auto fields = decode(line, 2);
            const auto& count = fields[1];
            const char* end = count.data() + count.size();
            check(!received && !filtered, "duplicate filter summary");
            auto number = std::from_chars(count.data(), end, filtered);
            check(number.ec == std::errc{} && number.ptr == end && filtered > 0 &&
                  filtered <= sent, "invalid filtered count");
            return;
        }
        auto status = decode(line, 3);
        std::cout << "Status queue=" << status[0] << " stored=" << status[1]
                  << " error=" << status[2] << '\n';
        check(!received && status[0] == "0" && status[1] == std::to_string(sent - filtered)
              && status[2] == "none", "invalid or unsuccessful status");
        std::cout << "Collector sent=" << sent << " filtered=" << filtered
                  << " pending=0" << std::endl;
        received = true;
    });
    check(received, "missing storage status");
    return result;
}

int main(int argc, char** argv)
{
    return run_stage(argc, argv, collect, SIGCHLD);
}
