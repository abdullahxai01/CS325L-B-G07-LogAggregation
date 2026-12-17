#pragma once
#include <pthread.h>
#include <semaphore.h>

// Ownership is local to one parent. Partially constructed objects unwind
// in reverse order if a later initialization throws.
class PosixMutex {
    pthread_mutex_t mutex;
public:
    PosixMutex();
    ~PosixMutex();
    PosixMutex(const PosixMutex&) = delete;
    PosixMutex& operator=(const PosixMutex&) = delete;
    void lock();
    void unlock() noexcept;
};

class Semaphore {
    sem_t sem;
public:
    explicit Semaphore(unsigned initial);
    ~Semaphore();
    Semaphore(const Semaphore&) = delete;
    Semaphore& operator=(const Semaphore&) = delete;
    void wait();
    bool try_wait();
    bool timed_wait();
    void post();
    int value();
};
