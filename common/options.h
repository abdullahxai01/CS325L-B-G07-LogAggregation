#pragma once
#include <charconv>
#include <cstdlib>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <string_view>

inline std::string choice(const char* key, std::initializer_list<std::string_view> allowed)
{
    const char* value = std::getenv(key);
    if (!value) return std::string(*allowed.begin());
    for (auto item : allowed)
        if (item == value) return value;
    throw std::invalid_argument(std::string("invalid ") + key);
}

inline int positive(const char* text)
{
    int value = 0;
    const char* end = text + std::string_view(text).size();
    auto result = std::from_chars(text, end, value);
    if (result.ec != std::errc{} || result.ptr != end || value <= 0)
        throw std::invalid_argument("expected a positive integer");
    return value;
}

struct Options {
    std::string collector = choice("B7_COLLECTOR", {"fcfs", "rr"});
    std::string parser = choice("B7_PARSER", {"fifo", "sjf", "priority"});
    std::string cache = choice("B7_CACHE", {"fifo", "lru"});
    int quantum = std::getenv("B7_QUANTUM") ? positive(std::getenv("B7_QUANTUM")) : 2;
    int capacity = std::getenv("B7_CAPACITY") ? positive(std::getenv("B7_CAPACITY")) : 64;
};
