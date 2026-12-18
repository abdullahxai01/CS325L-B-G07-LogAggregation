#include "pause.h"
#include "process.h"

#include <cerrno>
#include <csignal>
#include <chrono>
#include <poll.h>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <sys/wait.h>
#include <sys/prctl.h>
#include <unistd.h>

int run_worker(const std::string& module, const std::string& worker,
               const Prepare& prepare, const Handler& handle, Channels* source,
               const std::function<void()>& service)
{
    // Find the worker beside this Linux executable regardless of the current directory.
    std::error_code error;
    const auto executable = std::filesystem::read_symlink("/proc/self/exe", error);
    if (error) {
        std::cerr << "readlink: " << error.message() << '\n';
        return EXIT_FAILURE;
    }
    const auto path = executable.parent_path() / worker;

    int output[2];
    if (pipe(output) < 0) {
        std::perror("pipe");
        return EXIT_FAILURE;
    }

    const int input = source ? source->input : -1;
    // fork returns zero in the child and the child's PID in the parent.
    const pid_t parent = getpid();
    signals::block_interrupt();
    const pid_t child = fork();
    if (child == -1) {
        std::perror("fork");
        signals::unblock_interrupt();
        close(output[0]);
        close(output[1]);
        return EXIT_FAILURE;
    }
    if (child == 0) {
        setenv("B7_SUPERVISOR", std::to_string(parent).c_str(), 1);
        // Linux fallback if the launcher must forcibly terminate a stuck parent.
        if (prctl(PR_SET_PDEATHSIG, SIGKILL) < 0 || getppid() != parent) _exit(126);
        close(output[0]);
        if (dup2(output[1], STDOUT_FILENO) < 0 ||
            (input >= 0 && dup2(input, STDIN_FILENO) < 0)) {
            std::perror("dup2");
            _exit(126);
        }
        if (output[1] != STDOUT_FILENO) close(output[1]);
        if (input >= 0 && input != STDIN_FILENO) close(input);
        // A successful exec replaces the program while preserving the child's PID.
        execl(path.c_str(), worker.c_str(), handle ? "--pipeline" : nullptr, static_cast<char*>(nullptr));
        std::perror(path.c_str());
        _exit(127);  // Avoid flushing buffers inherited from the parent.
    }

    signals::unblock_interrupt();
    // Only the worker reads this FIFO. A stray reader would hide disconnections.
    if (source) {
        close(source->input);
        source->input = -1;
    }
    if (pipeline::shared) {
        pipeline::slot = module == "Collector" ? 0 : module == "Parser" ? 1 : 2;
        pipeline::shared->workers[pipeline::slot] = child;
    }
    std::cout << module << " parent PID " << getpid() << ", child PID " << child << std::endl;

    // Drain before waiting. Otherwise a worker can block on a full pipe forever.
    close(output[1]);
    bool drained = true;
    bool forwarded = false;
    int status = 0;
    pid_t result = 0;
    // Keep the status even if SIGCHLD arrives before the pipe is empty.
    auto events = [&] {
        if (signals::child_exit) {
            signals::child_exit = 0;
            std::cout << "Collector SIGCHLD for PID " << child << std::endl;
            if (result == 0) {
                do {
                    result = waitpid(child, &status, WNOHANG);
                } while (result < 0 && errno == EINTR);
            }
        }
        if (signals::stopping && !forwarded && result == 0) {
            forwarded = true;
            kill(child, SIGINT);
        }
    };
    try {
        nonblocking(output[0]);
        if (handle) {
            run_pair(module, output[0], prepare, handle, service, events);
        } else {
            read_lines(output[0], [](const std::string& line) {
                std::cout << line << '\n';
            }, events);
        }
    } catch (const std::exception& error) {
        std::cerr << module << ": " << error.what() << '\n';
        drained = false;
        if (result == 0) kill(child, SIGKILL);
    }
    close(output[0]);

    // EOF normally means the worker is exiting. Bound the wait in case it
    // closed stdout early and stalled. Always reap it, even after a timeout.
    using Clock = pipeline::ActiveClock;
    const auto deadline = Clock::now() + std::chrono::seconds(5);
    while (result == 0) {
        events();
        if (result != 0) break;
        result = waitpid(child, &status, WNOHANG);
        if (result == child || (result == -1 && errno != EINTR)) break;
        if (result < 0) result = 0; // interrupted wait
        if (Clock::now() >= deadline || signals::drain_expired()) {
            std::cerr << module << ": worker exit timeout\n";
            kill(child, SIGKILL);
            drained = false;
            do {
                result = waitpid(child, &status, 0);
            } while (result == -1 && errno == EINTR);
            break;
        }
        poll(nullptr, 0, 5);
    }

    if (result == child) events();
    if (service) service();
    if (result == -1) {
        std::perror("waitpid");
        return EXIT_FAILURE;
    }

    // Only a normal exit supplies an exit code.
    if (WIFEXITED(status)) {
        const int code = WEXITSTATUS(status);
        std::cout << module << " worker exited with status " << code << '\n';
        return drained && code == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    if (WIFSIGNALED(status)) {
        std::cerr << module << " worker terminated by signal " << WTERMSIG(status) << '\n';
    } else {
        std::cerr << module << " worker returned unexpected status\n";
    }
    return EXIT_FAILURE;
}

int run_stage(int argc, char** argv, const std::function<int(bool)>& stage, int special)
{
    try {
        signals::install(special);
        if (auto fd = std::getenv("B7_CLOCK_FD"))
            check(pipeline::attach(std::atoi(fd), false), "cannot map pipeline clock");
        check(argc == 1 || (argc == 2 && std::string(argv[1]) == "--pipeline"),
              "expected --pipeline or no arguments");
        return stage(argc == 2);
    } catch (const signals::StartupCancelled&) {
        std::cerr << argv[0] << ": startup interrupted, no input accepted\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << argv[0] << ": " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
