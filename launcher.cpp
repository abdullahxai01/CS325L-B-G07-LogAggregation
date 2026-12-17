#include "common/options.h"
#include "common/signals.h"
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <poll.h>
#include <string>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>
#include <algorithm>

int main(int argc, char** argv)
{
    if (argc != 2) return 1;
    try {
        Options config;
        std::cout << "Policies collector=" << config.collector << " quantum=" << config.quantum
                  << " parser=" << config.parser << " cache=" << config.cache
                  << " capacity=" << config.capacity << std::endl;
    } catch (const std::exception& error) {
        std::cerr << error.what() << "\n";
        return 1;
    }
    signals::install();
    // If a module dies during shutdown, adopt its worker so it can still be reaped.
    if (prctl(PR_SET_CHILD_SUBREAPER, 1) < 0) return 1;
    setenv("B7_SUPERVISOR", std::to_string(getpid()).c_str(), 1);
    if (const char* path = std::getenv("B7_ARCHIVE"))
        std::cout << "Archive: " << path << std::endl;
    std::vector<pid_t> modules;
    bool failed = false;
    signals::block_interrupt();
    for (const char* name : {"collector", "parser", "storage"}) {
        std::string program = std::string(argv[1]) + "/" + name;
        pid_t pid = fork();
        if (pid < 0) {
            std::perror("launcher fork");
            failed = true;
            signals::stopping = 1;
            break;
        }
        if (pid == 0) {
            execl(program.c_str(), name, "--pipeline", static_cast<char*>(nullptr));
            std::perror(name);
            _exit(127);
        }
        modules.push_back(pid);
    }

    signals::unblock_interrupt();
    const bool dashboard = std::getenv("B7_DASHBOARD") && modules.size() == 3;
    const auto parents = modules;
    if (dashboard) std::cout << "ready" << std::endl;

    using Clock = std::chrono::steady_clock;
    auto deadline = Clock::time_point::max();
    bool stopping = false;
    bool forced = false;
    for (;;) {
        // Only the launcher owns and reaps these PIDs. Never signal a stale GUI PID.
        pollfd control{STDIN_FILENO, POLLIN, 0};
        if (dashboard && poll(&control, 1, 0) > 0 && (control.revents & POLLIN)) {
            char command;
            if (read(0, &command, 1) == 1 && (command == 'R' || command == 'F')) {
                pid_t target = parents[command == 'R' ? 1 : 2];
                if (std::find(modules.begin(), modules.end(), target) == modules.end() ||
                    kill(target, command == 'R' ? SIGUSR1 : SIGUSR2) < 0)
                    std::cout << "request failed " << command << std::endl;
            }
        }
        if (signals::stopping && !stopping) {
            stopping = true;
            deadline = Clock::now() + std::chrono::seconds(4);
            for (pid_t pid : modules) kill(pid, SIGINT);
        }
        if (!forced && Clock::now() >= deadline) {
            forced = failed = true;
            std::cerr << "Shutdown deadline reached, pending records unconfirmed\n";
            for (pid_t pid : modules) kill(pid, SIGKILL);
        }
        int status;
        pid_t done = waitpid(-1, &status, WNOHANG);
        if (done < 0 && errno == EINTR) continue;
        if (done < 0 && errno == ECHILD) break;
        if (done < 0) return 1;
        if (done == 0) {
            poll(nullptr, 0, 10);
            continue;
        }
        modules.erase(std::remove(modules.begin(), modules.end(), done), modules.end());
        if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) failed = true;
    }
    // Only this launcher's fresh private directory can contain leftover FIFOs.
    if (failed) {
        for (const char* name : {"raw_logs", "parsed_logs", "pipeline_status"}) {
            struct stat info{};
            if (lstat(name, &info) == 0 && S_ISFIFO(info.st_mode) && info.st_uid == geteuid())
                unlink(name);
        }
        std::cerr << "Pipeline failed, unprocessed records possible\n";
    }
    return failed ? 1 : 0;
}
