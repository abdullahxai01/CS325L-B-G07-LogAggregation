#include "../common/process.h"
#include <iostream>
#include <unistd.h>

static int store(bool pipeline)
{
    if (!pipeline) {
        std::cout << "Storage worker PID " << getpid() << ", future task: raise alerts and archive logs\n";
        return 0;
    }
    nonblocking(STDOUT_FILENO);
    read_lines(STDIN_FILENO, [](const std::string& line) {
        if (line.rfind("@filtered|", 0) == 0) {
            decode(line, 2);
            write_all(STDOUT_FILENO, line + "\n");
            return;
        }
        auto parsed = decode(line, 4);
        for (const auto& field : parsed) check(!field.empty(), "empty parsed field");
        write_all(STDOUT_FILENO, encode(parsed));
    });
    return 0;
}

int main(int argc, char** argv)
{
    return run_stage(argc, argv, store);
}
