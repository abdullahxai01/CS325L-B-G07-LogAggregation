#include "../common/ipc.h"
#include <algorithm>
#include <cassert>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <iostream>
#include <system_error>
#include <unistd.h>

// Force short transfers and an interruption on real descriptors.
extern "C" ssize_t __real_read(int, void*, size_t);
extern "C" ssize_t __real_write(int, const void*, size_t);
extern "C" ssize_t __wrap_read(int fd, void* data, size_t size)
{
    static bool first = true;
    if (first) {
        first = false;
        errno = EINTR;
        return -1;
    }
    return __real_read(fd, data, std::min(size, size_t{3}));
}
extern "C" ssize_t __wrap_write(int fd, const void* data, size_t size)
{
    static bool first = true;
    if (first) {
        first = false;
        errno = EINTR;
        return -1;
    }
    return __real_write(fd, data, std::min(size, size_t{2}));
}

static void rejects(const std::function<void()>& action)
{
    try {
        action();
    } catch (const std::runtime_error&) {
        return;
    }
    assert(false);
}

int main()
{
    std::signal(SIGPIPE, SIG_IGN);
    Fields fields{"A", "123", "a|b\\c\n\r"};
    int fd[2];
    assert(pipe(fd) == 0);
    write_all(fd[1], encode(fields) + encode(fields));
    close(fd[1]);
    int count = 0;
    read_lines(fd[0], [&](const std::string& line) {
        assert(decode(line, 3) == fields);
        ++count;
    });
    assert(count == 2);
    close(fd[0]);
    rejects([] { decode("A|123", 3); });
    rejects([] { decode("A|123|bad\\z", 3); });
    rejects([] { decode("A|123|bad\\", 3); });
    rejects([] { encode({std::string(max_record, '|')}); });
    assert(encode({std::string(max_record, 'a')}).size() == max_record + 1);
    std::cout << "PASS escaping, malformed records, bounds, EINTR, short reads/writes and EOF\n";

    // A real named FIFO with a reader that disconnects before the write.
    char dir[] = "build/fifo.XXXXXX";
    assert(mkdtemp(dir));
    int cwd = open(".", O_RDONLY);
    assert(cwd >= 0 && chdir(dir) == 0);
    {
        Channels channel;
        channel.connect("raw_logs", "raw_logs");
        close(channel.input);
        channel.input = -1;
        try {
            write_all(channel.output, "record\n");
            assert(false);
        } catch (const std::system_error& error) {
            assert(error.code().value() == EPIPE);
        }
    }
    assert(fchdir(cwd) == 0);
    close(cwd);
    assert(rmdir(dir) == 0);
    std::cout << "PASS disconnected FIFO reader, EPIPE and cleanup\n";
}
