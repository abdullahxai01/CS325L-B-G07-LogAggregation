// Linked only into the test Collector. Observe real waits and count resource
// lifetimes without changing the production signal or queue code.
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <pthread.h>
#include <semaphore.h>
#include <unistd.h>

static int mutexes, semaphores, destroyed_mutexes, destroyed_sems;
static sem_t* slots;
static bool mode(const char* name)
{
    const char* value = std::getenv("M5_TEST");
    return value && std::strcmp(name, value) == 0;
}

extern "C" {
int __real_pthread_mutex_init(pthread_mutex_t*, const pthread_mutexattr_t*);
int __real_pthread_mutex_destroy(pthread_mutex_t*);
int __real_sem_init(sem_t*, int, unsigned);
int __real_sem_destroy(sem_t*);
int __real_sem_timedwait(sem_t*, const timespec*);
int __real_sem_wait(sem_t*);
ssize_t __real_write(int, const void*, size_t);

int __wrap_pthread_mutex_init(pthread_mutex_t* m, const pthread_mutexattr_t* attr)
{
    if (mode("mutex")) return EAGAIN;
    int rc = __real_pthread_mutex_init(m, attr);
    if (!rc) ++mutexes;
    return rc;
}

int __wrap_pthread_mutex_destroy(pthread_mutex_t* m)
{
    int rc = __real_pthread_mutex_destroy(m);
    if (!rc) ++destroyed_mutexes;
    return rc;
}

int __wrap_sem_init(sem_t* s, int shared, unsigned initial)
{
    if (shared || (semaphores == 0 && mode("records")) ||
        (semaphores == 1 && mode("slots")) || (semaphores == 2 && mode("gate"))) {
        errno = ENOSPC;
        return -1;
    }
    if (initial == 32) slots = s;
    int rc = __real_sem_init(s, shared, initial);
    if (!rc) {
        ++semaphores;
        std::fprintf(stderr, "sem_init private=%d initial=%u\n", shared == 0, initial);
    }
    return rc;
}

int __wrap_sem_destroy(sem_t* s)
{
    int rc = __real_sem_destroy(s);
    if (!rc) ++destroyed_sems;
    return rc;
}

int __wrap_sem_wait(sem_t* s)
{
    static thread_local bool first = true;
    if (first) {
        first = false;
        errno = EINTR;
        return -1;
    }
    return __real_sem_wait(s);
}

int __wrap_sem_timedwait(sem_t* s, const timespec* deadline)
{
    static thread_local bool first = true;
    if (first) {
        first = false;
        errno = EINTR;
        return -1;
    }
    int rc = __real_sem_timedwait(s, deadline);
    if (rc < 0 && errno == ETIMEDOUT) {
        std::fprintf(stderr, "blocked on %s\n", s == slots ? "slots" : "records");
        errno = ETIMEDOUT;
    }
    return rc;
}

ssize_t __wrap_write(int fd, const void* data, size_t size)
{
    if (fd > 2 && mode("full")) {
        static bool delayed = false;
        if (!delayed) {
            delayed = true;
            // The test releases the Forwarder after observing SIGINT at intake.
            for (int i = 0; i < 600 && access("release", F_OK) != 0; ++i)
                usleep(5000);
        }
    }
    return __real_write(fd, data, size);
}
}

__attribute__((destructor)) static void report()
{
    std::fprintf(stderr, "cleanup sem=%d/%d mutex=%d/%d\n",
                 destroyed_sems, semaphores, destroyed_mutexes, mutexes);
}

#include <csignal>
extern "C" int __real_kill(pid_t, int);
extern "C" int __wrap_kill(pid_t pid, int number)
{
    int rc = __real_kill(pid, number);
    if (number == SIGINT && !rc) std::fprintf(stderr, "interrupt relayed\n");
    return rc;
}
