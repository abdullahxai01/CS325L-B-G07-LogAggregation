#include "pause.h"
#include "ipc.h"
#include "signals.h"
#include <algorithm>

#include <cerrno>
#include <chrono>
#include <fcntl.h>
#include <poll.h>
#include <stdexcept>
#include <system_error>
#include <sys/stat.h>
#include <unistd.h>

void check(bool ok, std::string_view message)
{
    if (!ok) throw std::runtime_error(std::string(message));
}

static void fail(const char* operation)
{
    throw std::system_error(errno, std::generic_category(), operation);
}

std::string encode(const Fields& fields)
{
    std::string line;
    for (size_t i = 0; i < fields.size(); ++i) {
        if (i) line += '|';
        for (char c : fields[i]) {
            switch (c) {
            case '\n': line += "\\n"; break;
            case '\r': line += "\\r"; break;
            case '|': case '\\': line += '\\'; line += c; break;
            case '\0': throw std::runtime_error("NUL in record");
            default: line += c;
            }
            check(line.size() <= max_record, "encoded record too long");
        }
    }
    return line + '\n';
}

Fields decode(const std::string& line, size_t count)
{
    check(line.size() <= max_record, "record too long");
    Fields fields(1);
    bool escaped = false;
    for (char c : line) {
        if (escaped) {
            check(c == 'n' || c == 'r' || c == '|' || c == '\\', "bad escape");
            fields.back() += c == 'n' ? '\n' : c == 'r' ? '\r' : c;
            escaped = false;
        } else if (c == '\\') {
            escaped = true;
        } else if (c == '|') {
            fields.emplace_back();
        } else {
            check(c != '\0' && c != '\r' && c != '\n', "invalid record byte");
            fields.back() += c;
        }
    }
    check(!escaped && fields.size() == count, "malformed record");
    return fields;
}

void nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) fail("fcntl");
}

using Clock = pipeline::ActiveClock;
static constexpr auto timeout = std::chrono::seconds(5);

// POLLHUP may accompany the last bytes. Always read them before deciding EOF.
static void ready(int fd, short event, Clock::time_point deadline,
                  const std::function<void()>& service = {})
{
    pollfd item{fd, event, 0};
    for (;;) {
        if (service) service();
        check(!signals::drain_expired(), "shutdown timeout, pending records unconfirmed");
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now());
        check(ms.count() > 0, "IPC timeout");
        int result = poll(&item, 1, std::min<long>(ms.count(), 25));
        if (result > 0) return;
        if (result < 0 && errno != EINTR) fail("poll");
    }
}

void write_all(int fd, const std::string& data)
{
    size_t sent = 0;
    auto deadline = Clock::now() + timeout;
    while (sent < data.size()) {
        ssize_t n = write(fd, data.data() + sent, data.size() - sent);
        if (n > 0) {
            sent += n;
            deadline = Clock::now() + timeout;
        } else if (n < 0 && (errno == EAGAIN || errno == EINTR)) {
            ready(fd, POLLOUT, deadline);
        } else {
            fail("write");
        }
    }
}

bool LineReader::next(int fd, std::string& line, const std::function<void()>& service)
{
    line.clear();
    auto deadline = Clock::now() + timeout;
    if (service) service();
    for (;;) {
        if (pos == used) {
            ready(fd, POLLIN, deadline, service);
            ssize_t n = read(fd, buffer, sizeof buffer);
            if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
            if (n < 0) fail("read");
            if (n == 0) {
                check(line.empty(), "truncated record at EOF");
                return false;
            }
            pos = 0;
            used = n;
            deadline = Clock::now() + timeout;
        }
        char c = buffer[pos++];
        if (c == '\n') {
            if (service) service();
            return true;
        }
        check(line.size() < max_record, "record too long");
        line += c;
    }
}

void read_lines(int fd, const Handler& handle, const std::function<void()>& service)
{
    LineReader reader;
    std::string line;
    while (reader.next(fd, line, service)) handle(line);
}

static void validate(const struct stat& info, mode_t mode)
{
    check(info.st_uid == geteuid() && info.st_mode == mode, "unsafe IPC path");
}

void Channels::connect(const char* incoming, const char* outgoing)
{
    struct stat info{};
    if (lstat(".", &info) < 0) fail("runtime directory");
    validate(info, S_IFDIR | 0700);
    // Never take over or unlink an existing name.
    if (mkfifo(incoming, 0600) < 0) fail(incoming);
    if (lstat(incoming, &info) < 0) fail(incoming);
    validate(info, S_IFIFO | 0600);
    device = info.st_dev;
    inode = info.st_ino;
    owned = incoming;
    input = open(incoming, O_RDONLY | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC);
    if (input < 0 || fstat(input, &info) < 0) fail(incoming);
    validate(info, S_IFIFO | 0600);

    check(info.st_dev == device && info.st_ino == inode, "FIFO replaced");

    // Every reader opens first, breaking the circular dependency.
    auto deadline = Clock::now() + timeout;
    // Give concurrently starting peers a short chance to connect and drain.
    auto cancel = Clock::time_point::max();
    while (output < 0) {
        if (lstat(outgoing, &info) == 0) {
            validate(info, S_IFIFO | 0600);
            output = open(outgoing, O_WRONLY | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC);
            if (output >= 0) break;
            if (errno != ENXIO && errno != EINTR && errno != ENOENT) fail(outgoing);
        } else if (errno != ENOENT && errno != EINTR) {
            fail(outgoing);
        }
        if (signals::stopping) {
            signals::notify_supervisor();
            if (cancel == Clock::time_point::max())
                cancel = Clock::now() + std::chrono::milliseconds(200);
            if (Clock::now() >= cancel) throw signals::StartupCancelled{};
        }
        check(Clock::now() < deadline, "FIFO startup timeout");
        poll(nullptr, 0, 10);
    }
    if (fstat(output, &info) < 0) fail(outgoing);
    validate(info, S_IFIFO | 0600);
}

void Channels::finish_output()
{
    if (output >= 0) close(output);
    output = -1;
}

Channels::~Channels()
{
    finish_output();
    if (input >= 0) close(input);
    struct stat info{};
    if (!owned.empty() && lstat(owned.c_str(), &info) == 0 &&
        info.st_dev == device && info.st_ino == inode && S_ISFIFO(info.st_mode))
        unlink(owned.c_str());
}
