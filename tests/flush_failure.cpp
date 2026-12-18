// Test-only linker wrapper: fail the first flush, then use real disk sync.
#include <cerrno>

extern "C" int __real_fsync(int fd);
extern "C" int __wrap_fsync(int fd)
{
    static bool first = true;
    if (first) {
        first = false;
        errno = EIO;
        return -1;
    }
    return __real_fsync(fd);
}
