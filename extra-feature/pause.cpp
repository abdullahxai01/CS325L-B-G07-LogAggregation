#include <sys/prctl.h>
#include "../common/group.h"
#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <sys/wait.h>
#include <cerrno>

using Clock = std::chrono::steady_clock;
struct Times { double dispatch=0, confirmed=0; };

static pid_t waitFor(pid_t child,int& status,int flags)
{
    pid_t result;
    do { result=waitpid(child,&status,flags); } while (result<0 && errno==EINTR);
    return result;
}

// Every trial creates the same workload: ready children waiting on a pipe.
// Opening the gate after SIGCONT lets every child exit normally.
static Times trial(int count,bool grouped)
{
    int gate[2],ready[2];
    if (pipe(gate) || pipe(ready)) throw std::runtime_error("pipe");
    std::vector<pid_t> children;
    pid_t group=0;
    bool ok=true;
    for (int i=0;i<count;++i) {
        auto child=fork();
        if (child==0) {
            close(gate[1]);
            close(ready[0]);
            if (prctl(PR_SET_PDEATHSIG,SIGKILL) || getppid()==1 ||
                setpgid(0,group) || write(ready[1],"x",1)!=1) _exit(1);
            close(ready[1]);
            char byte;
            ssize_t n;
            do { n=read(gate[0],&byte,1); } while (n<0 && errno==EINTR);
            _exit(n==0 ? 0 : 1);
        }
        if (child<0) { ok=false; break; }
        children.push_back(child);
        if (!group) group=child;
        if (setpgid(child,group) || getpgid(child)!=group) { ok=false; break; }
    }
    close(gate[0]);
    close(ready[1]);
    char byte;
    for (int i=0;ok && i<count;++i) ok=read(ready[0],&byte,1)==1;
    close(ready[0]);
    ok=ok && pipeline::owned(group,children);
    auto start=Clock::now();
    if (ok && grouped) ok=killpg(group,SIGSTOP)==0;
    else if (ok) for (auto child: children) if (kill(child,SIGSTOP)) ok=false;
    auto sent=Clock::now();
    for (auto& child: children) {
        if (!ok) break;
        int status;
        if (waitFor(child,status,WUNTRACED)!=child) ok=false;
        else if (!WIFSTOPPED(status)) { child=-1; ok=false; }
        else if (WSTOPSIG(status)!=SIGSTOP) ok=false;
    }
    auto stopped=Clock::now();
    for (auto child: children) if (child>0 && kill(child,SIGCONT)) ok=false;
    close(gate[1]);
    for (auto child: children) if (child>0) {
        int status;
        if (waitFor(child,status,0)!=child || !WIFEXITED(status) || WEXITSTATUS(status)) ok=false;
    }
    if (!ok) throw std::runtime_error("invalid pause trial");
    using Ms=std::chrono::duration<double,std::milli>;
    return {Ms(sent-start).count(),Ms(stopped-start).count()};
}

int main()
try {
    constexpr int trials=20;
    std::ofstream csv("experiments/pause_results.csv");
    csv.exceptions(std::ios::badbit | std::ios::failbit);
    csv << "workers,trials,individual_dispatch_ms,group_dispatch_ms,individual_confirmed_ms,group_confirmed_ms\n";
    csv << std::fixed << std::setprecision(7);
    for (int n: {1,2,4,8,16,32}) {
        Times sums[2];
        for (int round=0;round<trials;++round) {
            for (int i=0;i<2;++i) {
                int method=(round+i)%2;
                auto elapsed=trial(n,method);
                sums[method].dispatch+=elapsed.dispatch;
                sums[method].confirmed+=elapsed.confirmed;
            }
        }
        csv << n << ',' << trials;
        for (auto sum:sums) csv << ',' << sum.dispatch/trials;
        for (auto sum:sums) csv << ',' << sum.confirmed/trials;
        csv << '\n';
    }
    csv.close();
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
