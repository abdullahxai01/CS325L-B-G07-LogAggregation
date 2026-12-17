// GNU linker wrappers for the test Collector only.
#include <cerrno>
#include <cstdlib>
#include <pthread.h>
#include <unistd.h>

extern "C" int __real_pthread_create(pthread_t*, const pthread_attr_t*, void* (*)(void*), void*);
extern "C" int __wrap_pthread_create(pthread_t* id, const pthread_attr_t* attr,
                                     void* (*start)(void*), void* arg)
{
    static int calls = 0;
    const char* fail = std::getenv("FAIL_CREATE");
    if (fail && ++calls == std::atoi(fail)) return EAGAIN;
    return __real_pthread_create(id, attr, start, arg);
}

extern "C" ssize_t __real_write(int, const void*, size_t);
extern "C" ssize_t __wrap_write(int fd, const void* data, size_t bytes)
{
    // Delay the first outgoing record to exercise a full queue.
    static bool delayed = false;
    if (fd > STDERR_FILENO && !delayed) {
        delayed = true;
        usleep(200000);
    }
    return __real_write(fd, data, bytes);
}
