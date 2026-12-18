#include "pause.h"
#include "threads.h"
#include "dashboard.h"
#include "signals.h"
#include "queue.h"

#include <atomic>
#include <poll.h>
#include <chrono>
#include <cstdio>
#include <exception>
#include <pthread.h>
#include <system_error>
#include <unistd.h>

namespace {
using namespace std::chrono_literals;
using Clock = pipeline::ActiveClock;
constexpr size_t stack_size = 1024 * 1024;

void checked(int rc, const char* operation)
{
    if (rc) throw std::system_error(rc, std::generic_category(), operation);
}

// The start gate is independent of both data semaphores. On a partial
// launch, release just the created threads with the queue already cancelled.
struct Team {
    RecordQueue queue;
    Semaphore start{0};
    std::atomic<int> finished{0};

    void cancel()
    {
        queue.cancel();
        signals::cancel_io = true;
    }
};

struct Job {
    const char* name;
    Team& team;
    std::function<void()> work;
    int request;
};

void* execute(void* argument)
{
    auto& job = *static_cast<Job*>(argument);
    auto& team = job.team;
    signals::data_thread = true;
    try {
        // Linux reports the stack of this live thread, independently of the
        // requested attributes passed to pthread_create.
        pthread_attr_t actual;
        checked(pthread_getattr_np(pthread_self(), &actual), "pthread_getattr_np");
        void* base = nullptr;
        size_t bytes = 0;
        int rc = pthread_attr_getstack(&actual, &base, &bytes);
        checked(pthread_attr_destroy(&actual), "pthread_attr_destroy");
        checked(rc, "pthread_attr_getstack");
        check(base && bytes == stack_size, "unexpected thread stack size");
        checked(pthread_setname_np(pthread_self(), job.name), "pthread_setname_np");
        dprintf(STDOUT_FILENO, "Thread %s pid=%d tid=%d pthread=%lu stack=%zu\n",
                job.name, getpid(), gettid(), pthread_self(), bytes);

        if (job.request) {
            sigset_t mask;
            sigemptyset(&mask);
            sigaddset(&mask, job.request);
            checked(pthread_sigmask(SIG_UNBLOCK, &mask, nullptr), "pthread_sigmask");
        }
        team.start.wait();
        if (!team.queue.stats().cancelled) job.work();
    } catch (const std::exception& error) {
        team.cancel();
        std::fprintf(stderr, "%s: %s\n", job.name, error.what());
    }
    ++team.finished;
    return nullptr;
}

void configure(pthread_attr_t& attr)
{
    checked(pthread_attr_setstacksize(&attr, stack_size), "pthread_attr_setstacksize");
    size_t bytes = 0;
    checked(pthread_attr_getstacksize(&attr, &bytes), "pthread_attr_getstacksize");
    check(bytes == stack_size, "invalid pthread stack configuration");
}
}

void run_pair(const std::string& module, int input, const Prepare& prepare,
              const Handler& consume, const std::function<void()>& service,
              const std::function<void()>& supervise)
{
    Team team;
    auto& queue = team.queue;
    queue.verify_permits();
    const bool parser = module == "Parser";
    const bool storage = module == "Storage";
    Job producer{parser ? "Parser" : storage ? "Alert" : "Reader", team, [&] {
        read_lines(input, [&](const std::string& line) { queue.push(prepare(line)); });
        queue.close();
    }, 0};
    Job consumer{parser ? "Filter" : storage ? "Archive" : "Forwarder", team, [&] {
        std::string record;
        while (queue.pop(record, service)) {
            if (service) service();
            consume(record);
            queue.complete();
        }
    }, parser ? SIGUSR1 : storage ? SIGUSR2 : 0};

    // Both pthreads inherit the mask. Only the consumer unblocks its request.
    // The main thread alone handles interrupts and child notifications.
    sigset_t mask, previous;
    sigemptyset(&mask);
    sigaddset(&mask, SIGINT);
    sigaddset(&mask, SIGCHLD);
    if (consumer.request) sigaddset(&mask, consumer.request);
    pthread_attr_t attr;
    checked(pthread_attr_init(&attr), "pthread_attr_init");
    pthread_t ids[2];
    int created = 0;
    bool masked = false;
    std::exception_ptr failure;
    try {
        configure(attr);
        checked(pthread_sigmask(SIG_BLOCK, &mask, &previous), "pthread_sigmask");
        masked = true;
        for (Job* job : {&producer, &consumer}) {
            checked(pthread_create(&ids[created], &attr, execute, job), "pthread_create");
            ++created;
        }
        sigset_t control = previous;
        if (consumer.request) sigaddset(&control, consumer.request);
        checked(pthread_sigmask(SIG_SETMASK, &control, nullptr), "pthread_sigmask");
    } catch (...) {
        failure = std::current_exception();
        team.cancel();
    }
    int destroy_rc = pthread_attr_destroy(&attr);

    // No thread can be left waiting on a gate that failed to open.
    try {
        for (int i = 0; i < created; ++i) team.start.post();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Invalid start gate: %s\n", error.what());
        _exit(1);
    }

    // Join only after both entry points report completion. A stalled IPC
    // operation checks cancel_io in poll. Never destroy a live thread's queue.
    auto report = [&](QueueStats state, bool final) {
        if (!dashboard::enabled()) return;
        auto line = "queue " + module + " " + std::to_string(state.queued) + " " +
                    std::to_string(RecordQueue::capacity) + " " + std::to_string(state.inserted) +
                    " " + std::to_string(state.processed);
        if (final) dprintf(STDOUT_FILENO, "%s\n", line.c_str());
        else dashboard::send(line);
    };
    dashboard::Sample timer;
    size_t last = 0;
    auto progress = Clock::now();
    while (team.finished.load() < created) {
        supervise();
        if (signals::drain_expired()) team.cancel();
        auto current = queue.stats();
        if (timer.due()) report(current, false);
        if (last != current.processed) {
            last = current.processed;
            progress = Clock::now();
        }
        if (Clock::now() - progress > 12s) {
            std::fprintf(stderr, "%s: stalled threads, pending records unconfirmed\n", module.c_str());
            _exit(1); // Launcher reaps descendants and removes stranded FIFOs.
        }
        poll(nullptr, 0, 10); // Sleep between signal and worker checks.
    }
    for (int i = 0; i < created; ++i) {
        int rc = pthread_join(ids[i], nullptr);
        if (rc) {
            std::fprintf(stderr, "pthread_join failed: %d\n", rc);
            _exit(1);
        }
    }
    if (masked) checked(pthread_sigmask(SIG_SETMASK, &previous, nullptr), "pthread_sigmask");
    auto permits = queue.verify_permits();
    auto final = queue.stats();
    report(final, true);
    dprintf(STDOUT_FILENO, "%s permits records=%d slots=%d empty_waits=%zu pending=%zu\n",
            module.c_str(), permits.records, permits.slots,
            final.empty_waits, final.inserted - final.processed);
    dprintf(STDOUT_FILENO, "%s joined=%d capacity=%zu peak=%zu waits=%zu processed=%zu\n",
            module.c_str(), created, RecordQueue::capacity, final.peak, final.full_waits, final.processed);
    checked(destroy_rc, "pthread_attr_destroy");
    if (failure) std::rethrow_exception(failure);
    check(!final.cancelled && final.eof && final.processed == final.inserted, "thread failure, pending records unconfirmed");
}
