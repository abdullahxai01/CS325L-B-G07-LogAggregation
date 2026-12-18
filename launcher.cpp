#include "common/group.h"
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
    pipeline::Group group;
    int clockFd = memfd_create("b7-clock",0);
    int gate[2];
    if (clockFd<0 || ftruncate(clockFd,sizeof(pipeline::Shared)) ||
        !pipeline::attach(clockFd,true) || pipe(gate) ||
        setenv("B7_CLOCK_FD",std::to_string(clockFd).c_str(),1)) {
        std::perror("pipeline startup");
        return 1;
    }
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
            close(gate[1]);
            // The first child leads. Nobody enters a module until the
            // launcher has checked all three memberships.
            if (setpgid(0,group.id < 0 ? 0 : group.id)) _exit(126);
            char token;
            if (read(gate[0],&token,1)!=1) _exit(126);
            close(gate[0]);
            execl(program.c_str(), name, "--pipeline", static_cast<char*>(nullptr));
            std::perror(name);
            _exit(127);
        }
        modules.push_back(pid);
        if (group.id<0) group.id=pid;
        if (setpgid(pid,group.id) || getpgid(pid)!=group.id || group.id==getpgrp()) {
            std::perror("pipeline process group");
            failed=true;
            break;
        }
    }

    close(gate[0]);
    if (!failed && write(gate[1],"run",3)!=3) failed=true;
    close(gate[1]);
    if (failed) signals::stopping=1;
    signals::unblock_interrupt();
    const bool dashboard = std::getenv("B7_DASHBOARD") && modules.size() == 3;
    const auto parents = modules;
    const bool controlEnabled = dashboard || std::getenv("B7_CONTROL");
    if (controlEnabled && !failed) dprintf(1,"group %d\nready\n",group.id);

    using Clock = std::chrono::steady_clock;
    auto deadline = Clock::time_point::max();
    bool stopping = false;
    bool forced = false;
    for (;;) {
        // Only the launcher owns and reaps these PIDs. Never signal a stale GUI PID.
        pollfd control{STDIN_FILENO, POLLIN, 0};
        if (controlEnabled && !stopping && poll(&control, 1, 0) > 0 && (control.revents & POLLIN)) {
            char command;
            if (read(0,&command,1)!=1) command=0;
            if (command=='P') {
                if (!group.pause(modules)) dprintf(1,"pause unavailable\n");
            } else if (command=='C') {
                if (group.resume(modules)) dprintf(1,"resumed %d\n",group.id);
                else signals::stopping=1;
            } else if (dashboard && !group.paused && (command=='R' || command=='F')) {
                pid_t target = parents[command == 'R' ? 1 : 2];
                if (std::find(modules.begin(), modules.end(), target) == modules.end() ||
                    kill(target, command == 'R' ? SIGUSR1 : SIGUSR2) < 0)
                    std::cout << "request failed " << command << std::endl;
            }
        }
        if (group.paused && !group.complete(modules,false)) {
            std::cerr << "Group member exited while paused\n";
            failed=true;
            signals::stopping=1;
        }
        if (signals::stopping && !stopping) {
            stopping = true;
            deadline = Clock::now() + std::chrono::seconds(4);
            pipeline::shared->shutdown=true;
            for (pid_t pid : modules) kill(pid, SIGINT);
            // Pending SIGINT plus the shared intake flag prevent a new
            // Collector turn when a paused pipeline wakes for shutdown.
            if (group.paused && pipeline::owned(group.id,modules)) {
                killpg(group.id,SIGINT);
                if (!group.resume(modules)) failed=true;
            }
        }
        if (!forced && Clock::now() >= deadline) {
            forced = failed = true;
            std::cerr << "Shutdown deadline reached, pending records unconfirmed\n";
            if (pipeline::owned(group.id,modules)) killpg(group.id,SIGKILL);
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
