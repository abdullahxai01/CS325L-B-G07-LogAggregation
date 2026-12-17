#pragma once
#include <atomic>
#include <csignal>

namespace signals {
extern thread_local bool data_thread;
extern std::atomic<bool> cancel_io;
extern volatile sig_atomic_t stopping;
extern volatile sig_atomic_t child_exit;
extern volatile sig_atomic_t reload;
extern volatile sig_atomic_t flush;

void install(int special = 0);
void block_interrupt();
void unblock_interrupt();
void notify_supervisor();
bool drain_expired();
struct StartupCancelled {};
}
