/* GNU linker wrappers used only in temporary test builds. */
#include <cerrno>
#include <iostream>
#include <cstdlib>
#include <sys/wait.h>
#include <unistd.h>

// Keep the exact symbol names expected by the GNU linker.
extern "C" {
pid_t __real_fork();
pid_t __real_waitpid(pid_t pid, int *status, int options);

pid_t __wrap_fork()
{
    if (std::getenv("M1_FAIL_FORK")) {
        errno = EAGAIN;
        return -1;
    }
    return __real_fork();
}

pid_t __wrap_waitpid(pid_t pid, int *status, int options)
{
    static bool interrupted = false;
    if (!interrupted) {
        interrupted = true;
        errno = EINTR;
        return -1;
    }

    pid_t result = __real_waitpid(pid, status, options);
    /* Check before the parent exits, so adoption by init cannot hide a zombie. */
    if (pid > 0 && result == pid &&
        __real_waitpid(pid, nullptr, WNOHANG) == -1 && errno == ECHILD) {
        std::cout << "Verified EINTR retry and reaping\n";
    }
    return result;
}
} // extern "C"
