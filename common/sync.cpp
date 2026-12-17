#include "sync.h"
#include <cerrno>
#include <cstdio>
#include <ctime>
#include <exception>
#include <system_error>

static void check_error(int code, const char* operation)
{
    if (code) throw std::system_error(code, std::generic_category(), operation);
}

PosixMutex::PosixMutex()
{
    check_error(pthread_mutex_init(&mutex, nullptr), "pthread_mutex_init");
}

PosixMutex::~PosixMutex()
{
    int rc = pthread_mutex_destroy(&mutex);
    if (rc) std::fprintf(stderr, "pthread_mutex_destroy failed: %d\n", rc);
}

void PosixMutex::lock()
{
    check_error(pthread_mutex_lock(&mutex), "pthread_mutex_lock");
}

void PosixMutex::unlock() noexcept
{
    if (pthread_mutex_unlock(&mutex) != 0) std::terminate();
}

Semaphore::Semaphore(unsigned initial)
{
    if (sem_init(&sem, 0, initial) < 0) check_error(errno, "sem_init");
}

Semaphore::~Semaphore()
{
    if (sem_destroy(&sem) < 0) std::perror("sem_destroy");
}

void Semaphore::wait()
{
    while (sem_wait(&sem) < 0)
        if (errno != EINTR) check_error(errno, "sem_wait");
}

bool Semaphore::try_wait()
{
    while (sem_trywait(&sem) < 0) {
        if (errno == EAGAIN) return false;
        if (errno != EINTR) check_error(errno, "sem_trywait");
    }
    return true;
}

bool Semaphore::timed_wait()
{
    // Keep one absolute deadline across EINTR. A timeout lets the caller
    // check cancellation, EOF and pending filter/flush requests.
    timespec deadline{};
    if (clock_gettime(CLOCK_REALTIME, &deadline) < 0) check_error(errno, "clock_gettime");
    deadline.tv_nsec += 20000000; // 20 ms
    if (deadline.tv_nsec >= 1000000000) {
        ++deadline.tv_sec;
        deadline.tv_nsec -= 1000000000;
    }
    while (sem_timedwait(&sem, &deadline) < 0) {
        if (errno == ETIMEDOUT) return false;
        if (errno != EINTR) check_error(errno, "sem_timedwait");
    }
    return true;
}

void Semaphore::post()
{
    if (sem_post(&sem) < 0) check_error(errno, "sem_post");
}

int Semaphore::value()
{
    int count;
    if (sem_getvalue(&sem, &count) < 0) check_error(errno, "sem_getvalue");
    return count;
}
