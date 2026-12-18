#include "../common/queue.h"
#include "../module3-242788/cache.h"
#include <cassert>
#include <chrono>
#include <iostream>
#include <cerrno>
#include <system_error>
#include <stdexcept>
#include <thread>

using namespace std::chrono_literals;

static void permits(RecordQueue& queue, int records)
{
    auto actual = queue.verify_permits();
    assert(actual.records == records && actual.slots == 32 - records);
}

static void wait_for_block(RecordQueue& queue, bool full)
{
    for (int i = 0; i < 1000; ++i) {
        auto stats = queue.stats();
        if (full ? stats.full_waits : stats.empty_waits) return;
        std::this_thread::sleep_for(1ms);
    }
    assert(false);
}

// A one-shot failure after a permit is acquired must restore the permit.
static thread_local bool fail_post = false;
extern "C" int __real_sem_post(sem_t*);
extern "C" int __wrap_sem_post(sem_t* sem)
{
    if (fail_post) {
        fail_post = false;
        errno = EOVERFLOW;
        return -1;
    }
    return __real_sem_post(sem);
}

static void rollback()
{
    RecordQueue queue;
    fail_post = true;
    try { queue.push("discard"); assert(false); }
    catch (const std::system_error& e) { assert(e.code().value() == EOVERFLOW); }
    permits(queue, 0);
    queue.push("keep");
    std::string line;
    fail_post = true;
    try { queue.pop(line); assert(false); }
    catch (const std::system_error& e) { assert(e.code().value() == EOVERFLOW); }
    permits(queue, 1);
    assert(queue.pop(line) && line == "keep");
    queue.complete();
    permits(queue, 0);
    std::cout << "PASS failed post rollback on push and pop, record and permits restored\n";
}

static void handoff()
{
    RecordQueue queue;
    permits(queue, 0);
    std::thread consumer([&] {
        std::string record;
        assert(queue.pop(record) && record == "wake");
        queue.complete();
    });
    wait_for_block(queue, false);
    queue.push("wake");
    consumer.join();
    for (int i = 0; i < 32; ++i) queue.push(std::to_string(i));
    permits(queue, 32);
    std::thread producer([&] { queue.push("32"); queue.close(); });
    wait_for_block(queue, true);
    for (int i = 0; i <= 32; ++i) {
        std::string line;
        assert(queue.pop(line) && line == std::to_string(i));
        queue.complete();
    }
    producer.join();
    std::string line;
    assert(!queue.pop(line));
    permits(queue, 0);
    assert(queue.stats().processed == 34);
    std::cout << "PASS empty 0/32 -> full 32/0 -> drained 0/32, real wakeups and EOF\n";
}

static void cancellation()
{
    RecordQueue empty;
    std::thread consumer([&] {
        std::string line;
        assert(!empty.pop(line));
    });
    wait_for_block(empty, false);
    empty.cancel();
    consumer.join();
    permits(empty, 0);
    RecordQueue full;
    for (int i = 0; i < 32; ++i) full.push("pending");
    std::thread producer([&] {
        try { full.push("extra"); assert(false); }
        catch (const std::runtime_error&) {}
    });
    wait_for_block(full, true);
    full.cancel();
    producer.join();
    permits(full, 32);
    assert(full.stats().inserted == 32);
    std::cout << "PASS cancellation with empty and full queues, no synthetic permits\n";
}

static void stress()
{
    RecordQueue queue;
    std::thread producer([&] {
        for (int i = 0; i < 50000; ++i) queue.push(std::to_string(i));
        queue.close();
    });
    std::string line;
    int count = 0;
    while (queue.pop(line)) {
        assert(line == std::to_string(count++));
        queue.complete();
    }
    producer.join();
    permits(queue, 0);
    assert(count == 50000 && queue.stats().peak <= 32);
    std::cout << "PASS 50000 concurrent ordered transfers, peak=" << queue.stats().peak << "\n";
}

static void cache_test(Replacement policy)
{
    ArchiveCache cache(policy);
    Semaphore start_batch(0), read_done(0);
    // Keep the first key live until the reader finishes each batch. The other
    // 63 inserts and all 64 lookups can run concurrently.
    std::thread writer([&] {
        for (int batch = 0; batch < 500; ++batch) {
            cache.insert("first-" + std::to_string(batch), std::to_string(batch));
            assert(cache.size() == (batch ? 64 : 1));
            start_batch.post();
            for (int i = 1; i < 64; ++i)
                cache.insert(std::to_string(batch * 64 + i), std::to_string(batch));
            read_done.wait();
            assert(cache.size() == 64 && cache.lookup(std::to_string(batch * 64 + 63)) == std::to_string(batch));
        }
    });
    for (int batch = 0; batch < 500; ++batch) {
        start_batch.wait();
        for (int i = 0; i < 64; ++i) {
            assert(cache.lookup("first-" + std::to_string(batch)) == std::to_string(batch));
            assert(cache.size() <= 64);
        }
        read_done.post();
    }
    writer.join();
    auto stats = cache.stats();
    assert(stats.evictions == 31936 && stats.lookups == 32500 && stats.misses == 0);
    std::cout << "PASS " << (policy == Replacement::fifo ? "FIFO" : "LRU")
              << " cache 32000 inserts, 32000 reader lookups, 31936 evictions, capacity=64\n";
}

int main()
{
    rollback();
    handoff();
    cancellation();
    stress();
    cache_test(Replacement::fifo);
    cache_test(Replacement::lru);
}
