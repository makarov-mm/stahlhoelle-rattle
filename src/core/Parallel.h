#pragma once
// Spreads a loop over independent items across the cores of the machine.

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <exception>
#include <mutex>
#include <thread>
#include <vector>

// Calls `body(i)` once for every i in [0, count) and returns when all calls are done. The calls run on several
// threads in no particular order, so they must not depend on each other: each may only write what no other call
// touches. `threads` caps how many run at once; 0 means one per hardware thread. The first exception that a call
// throws is rethrown here, after the calls already under way have finished.
template <typename Body> void parallelFor(std::size_t count, Body &&body, unsigned threads = 0) {
    if (threads == 0)
        threads = std::max(1u, std::thread::hardware_concurrency());

    const std::size_t workers = std::min<std::size_t>(count, threads);

    if (workers <= 1) {
        for (std::size_t i = 0; i < count; ++i)
            body(i);
        return;
    }

    std::atomic<std::size_t> next{0};
    std::exception_ptr failure;
    std::mutex failureGuard;

    const auto work = [&] {
        try {
            for (std::size_t i = next.fetch_add(1); i < count; i = next.fetch_add(1))
                body(i);
        } catch (...) {
            next.store(count); // nobody starts another item
            const std::lock_guard lock{failureGuard};
            if (!failure)
                failure = std::current_exception();
        }
    };

    // The calling thread takes its share, so `workers - 1` threads are started.
    std::vector<std::thread> pool;
    pool.reserve(workers - 1);

    try {
        for (std::size_t i = 1; i < workers; ++i)
            pool.emplace_back(work);
    } catch (...) {
        // Out of threads: those that did start, and this one, still finish the loop.
    }

    work();

    for (std::thread &thread : pool)
        thread.join();
    
    if (failure)
        std::rethrow_exception(failure);
}
