#pragma once

#include <functional>
#include <string>
#include <vector>
#include <string_view>
#include <sys/types.h>

using Fields = std::vector<std::string>;
using Handler = std::function<void(const std::string&)>;
constexpr size_t max_record = 4096; // Encoded bytes, excluding the newline.

std::string encode(const Fields& fields);
Fields decode(const std::string& line, size_t count);
void write_all(int fd, const std::string& data);
// A source keeps the unread tail of one POSIX read between RR turns.
class LineReader {
    char buffer[512];
    ssize_t pos = 0, used = 0;
public:
    bool next(int fd, std::string& line, const std::function<void()>& service = {});
};

void read_lines(int fd, const Handler& handle, const std::function<void()>& service = {});
void nonblocking(int fd);
void check(bool ok, std::string_view message);

// The launcher gives each run its own private working directory.
class Channels {
public:
    int input = -1;
    int output = -1;
    void connect(const char* incoming, const char* outgoing);
    void finish_output();
    ~Channels();
private:
    std::string owned;
    dev_t device = 0;
    ino_t inode = 0;
};
