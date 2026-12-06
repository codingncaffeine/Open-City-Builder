// jobs::ParallelFor over the pool runner (jobs/ParallelRunner.cpp): every chunk runs exactly once, the chunks are the same
// whatever the number of workers, the result of a pass that writes each chunk's output to its own place is the same with
// and without workers, a ParallelFor inside a chunk runs in order on that chunk's thread, and without a pool the chunks
// run in order on the caller. Built with the thread sanitizer too (SAN=thread scripts/run_tests.sh).
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <thread>
#include <vector>

#include "jobs/ParallelRunner.h"
#include "platform/MainThread.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

static std::vector<std::uint64_t> Pass(std::size_t count, std::size_t chunkSize, std::vector<std::size_t>* chunkOfItem) {
    std::vector<std::uint64_t> out(count, 0);
    if (chunkOfItem) chunkOfItem->assign(count, ~std::size_t(0));
    jobs::ParallelFor(count, chunkSize, [&](std::size_t begin, std::size_t end, std::size_t chunk) {
        for (std::size_t i = begin; i < end; ++i) {
            std::uint64_t v = i * 2654435761u + 12345;
            for (int k = 0; k < 50; ++k) v = v * 6364136223846793005ull + 1442695040888963407ull;
            out[i] += v;   // += : a chunk run twice would show
            if (chunkOfItem) (*chunkOfItem)[i] = chunk;
        }
    });
    return out;
}

int main() {
    platform::MarkMainThread();
    // no pool: in order, on the caller
    {
        std::vector<std::size_t> order;
        const std::thread::id self = std::this_thread::get_id();
        bool sameThread = true;
        jobs::ParallelFor(10, 3, [&](std::size_t begin, std::size_t end, std::size_t chunk) {
            order.push_back(chunk);
            sameThread = sameThread && std::this_thread::get_id() == self;
            CHECK(begin == chunk * 3 && end == (chunk == 3 ? 10u : begin + 3));
        });
        CHECK(order.size() == 4 && order[0] == 0 && order[1] == 1 && order[2] == 2 && order[3] == 3 && sameThread);
        CHECK(!jobs::ParallelOn());
    }
    std::vector<std::size_t> serialChunks;
    const std::vector<std::uint64_t> serial = Pass(10007, 64, &serialChunks);

    for (std::size_t workers : {1u, 3u, 7u}) {
        jobs::JobSystem pool(workers);
        jobs::SetParallelPool(&pool);
        CHECK(jobs::ParallelOn());
        for (int round = 0; round < 20; ++round) {
            std::vector<std::size_t> chunks;
            const std::vector<std::uint64_t> threaded = Pass(10007, 64, &chunks);
            CHECK(threaded == serial);     // the same result
            CHECK(chunks == serialChunks); // from the same chunks
        }
        // more than one thread took part (with more than one worker and enough chunks, over a few tries)
        std::atomic<int> others{0}, wrongThreadAnswer{0};
        const std::thread::id self = std::this_thread::get_id();
        // The caller holds its own chunk until a worker has taken one (up to ten seconds in all): on a loaded machine
        // the caller could otherwise finish every chunk before a worker is scheduled.
        const auto giveUp = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        for (int round = 0; round < 50 && others.load() == 0; ++round)
            jobs::ParallelFor(4000, 1, [&](std::size_t, std::size_t, std::size_t) {
                if (std::this_thread::get_id() != self) others.fetch_add(1, std::memory_order_relaxed);
                else while (others.load(std::memory_order_relaxed) == 0 && std::chrono::steady_clock::now() < giveUp) std::this_thread::yield();
                // what the main-thread check (platform/MainThread.h) decides by: only the caller is the main thread
                if (platform::OnMainThread() != (std::this_thread::get_id() == self)) wrongThreadAnswer.fetch_add(1, std::memory_order_relaxed);
            });
        CHECK(others.load() > 0);
        CHECK(wrongThreadAnswer.load() == 0);
        // a pass inside a chunk: in order, on the chunk's own thread
        std::atomic<int> nestedWrong{0};
        std::vector<std::uint64_t> sums(16, 0);
        jobs::ParallelFor(16, 1, [&](std::size_t begin, std::size_t, std::size_t) {
            const std::thread::id mine = std::this_thread::get_id();
            std::size_t expected = 0;
            jobs::ParallelFor(100, 7, [&](std::size_t b, std::size_t e, std::size_t chunk) {
                if (std::this_thread::get_id() != mine || chunk != expected) nestedWrong.fetch_add(1);
                ++expected;
                for (std::size_t i = b; i < e; ++i) sums[begin] += i;
            });
        });
        CHECK(nestedWrong.load() == 0);
        for (std::uint64_t sum : sums) CHECK(sum == 4950);
        // one chunk, and none
        int single = 0;
        jobs::ParallelFor(5, 100, [&](std::size_t begin, std::size_t end, std::size_t chunk) { single += int(end - begin) + int(chunk); });
        CHECK(single == 5);
        jobs::ParallelFor(0, 8, [&](std::size_t, std::size_t, std::size_t) { ++failures; });
        jobs::SetParallelPool(nullptr);
        CHECK(!jobs::ParallelOn());
    }
    if (failures == 0) std::printf("jobs_parallelfor: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
