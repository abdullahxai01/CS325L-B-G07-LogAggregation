#pragma once
#include "pause.h"
#include "signals.h"
#include <csignal>
#include <cstdio>
#include <dirent.h>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace pipeline {
using Clock = std::chrono::steady_clock;

// The launcher alone creates this group. Require at least one unreaped
// child still in it, even during recovery from a partially failed launch.
inline bool owned(pid_t group, const std::vector<pid_t>& children)
{
    if (group <= 1 || group == getpgrp() || group == tcgetpgrp(STDIN_FILENO)) return false;
    for (auto child : children)
        if (child > 1 && getpgid(child) == group) return true;
    return false;
}

inline char state(const std::string& path)
{
    std::ifstream file(path + "/stat");
    std::string line;
    std::getline(file,line);
    auto end = line.rfind(')');
    return end != std::string::npos && end+2 < line.size() ? line[end+2] : '?';
}

// Check all pthreads too. A stopped leader alone does not prove the
// forwarder or archive thread has stopped.
inline bool stopped(pid_t pid)
{
    std::string path = "/proc/" + std::to_string(pid) + "/task";
    DIR* tasks = opendir(path.c_str());
    if (!tasks) return false;
    int count = 0;
    while (auto entry = readdir(tasks)) {
        if (entry->d_name[0] == '.') continue;
        if (state(path + "/" + entry->d_name) != 'T') { count = 0; break; }
        ++count;
    }
    closedir(tasks);
    return count > 0;
}

struct Group {
    pid_t id = -1;
    bool paused = false;
    Clock::time_point start;

    bool complete(const std::vector<pid_t>& parents, bool checkStop)
    {
        if (parents.size()!=3 || !owned(id,parents)) return false;
        for (int i=0; i<3; ++i) {
            for (int pid : {parents[i],shared->workers[i].load()}) {
                if (pid<=1 || getpgid(pid)!=id) return false;
                auto s = state("/proc/"+std::to_string(pid));
                if (s=='Z' || s=='X' || s=='?' || (checkStop && !stopped(pid))) return false;
            }
        }
        return true;
    }

    bool resume(const std::vector<pid_t>& parents)
    {
        if (!paused) return true;
        if (!owned(id,parents)) return false;
        auto elapsed = Clock::now()-start;
        shared->pausedNs += std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count();
        if (killpg(id,SIGCONT)) return false;
        paused=false;
        return true;
    }

    bool pause(const std::vector<pid_t>& parents)
    {
        if (paused) return true;
        if (!complete(parents,false)) return false;
        start=Clock::now();
        if (killpg(id,SIGSTOP)) return false;
        paused=true;
        while (!signals::stopping && Clock::now()-start < std::chrono::seconds(1)) {
            if (complete(parents,true)) {
                double ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
                dprintf(1,"paused %d %.6f %d %d %d\n",id,ms,shared->queued[0].load(),
                        shared->queued[1].load(),shared->queued[2].load());
                return true;
            }
            if (!complete(parents,false)) break;
            usleep(500);
        }
        if (!signals::stopping && !resume(parents)) signals::stopping=1;
        return false;
    }
};
}
