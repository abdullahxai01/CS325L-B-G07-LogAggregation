#include "signals.h"
#include <chrono>
#include <system_error>
#include <cerrno>
#include <cstdlib>
#include <string>
#include <unistd.h>

namespace signals {
thread_local bool data_thread = false;
std::atomic<bool> cancel_io{false};
volatile sig_atomic_t stopping = 0;
volatile sig_atomic_t child_exit = 0;
volatile sig_atomic_t reload = 0;
volatile sig_atomic_t flush = 0;

// These assignments are the only operations performed in signal context.
static void notify(int number)
{
    switch (number) {
    case SIGINT:  stopping = 1; break;
    case SIGCHLD: child_exit = 1; break;
    case SIGUSR1: reload = 1; break;
    case SIGUSR2: flush = 1; break;
    }
}

static void interrupt_mask(int how)
{
    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGINT);
    if (sigprocmask(how, &mask, nullptr) == -1)
        throw std::system_error(errno, std::generic_category(), "sigprocmask");
}

void block_interrupt()
{
    // Keep Ctrl+C pending across fork/exec until the new program installs its handler.
    interrupt_mask(SIG_BLOCK);
}

void unblock_interrupt()
{
    interrupt_mask(SIG_UNBLOCK);
}

void install(int special)
{
    struct sigaction action{};
    sigemptyset(&action.sa_mask);
    action.sa_handler = notify;
    action.sa_flags = SA_NOCLDSTOP;
    if (sigaction(SIGINT, &action, nullptr) < 0 ||
        (special && sigaction(special, &action, nullptr) < 0))
        throw std::system_error(errno, std::generic_category(), "sigaction");
    action.sa_handler = SIG_IGN;
    if (sigaction(SIGPIPE, &action, nullptr) < 0)
        throw std::system_error(errno, std::generic_category(), "SIGPIPE");
    unblock_interrupt();
}

void notify_supervisor()
{
    // Relay a direct interrupt up the process tree once. Never signal an
    // unrelated shell when a module was launched on its own.
    static bool sent = false;
    if (!stopping || sent) return;
    sent = true;
    const char* expected = std::getenv("B7_SUPERVISOR");
    const pid_t parent = getppid();
    if (expected && parent > 1 && std::to_string(parent) == expected)
        kill(parent, SIGINT);
}

bool drain_expired()
{
    // Data threads never read the control thread’s signal flags.
    if (data_thread) return cancel_io.load();
    if (!stopping) return false;
    notify_supervisor();
    using Clock = std::chrono::steady_clock;
    static const auto deadline = Clock::now() + std::chrono::seconds(2);
    return Clock::now() >= deadline;
}
}
