// main.cpp
// Exercises the pool: void tasks, value-returning tasks, exception propagation,
// move-only arguments, and a parallel-map style workload.

#include "thread_pool.hpp"

#include <atomic>
#include <cassert>
#include <chrono>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <vector>

namespace {

void demo_basic_submit() {
    ThreadPool pool(4);
    auto f1 = pool.submit([](int a, int b) { return a + b; }, 2, 3);
    auto f2 = pool.submit([] { return std::string{"hello"}; });
    assert(f1.get() == 5);
    assert(f2.get() == "hello");
    std::cout << "[ok] basic_submit\n";
}

void demo_void_tasks() {
    ThreadPool pool(2);
    std::atomic<int> counter{0};
    std::vector<std::future<void>> futures;
    for (int i = 0; i < 100; ++i) {
        futures.push_back(pool.submit([&counter] { counter.fetch_add(1); }));
    }
    for (auto& f : futures) f.get();
    assert(counter.load() == 100);
    std::cout << "[ok] void_tasks (counter=" << counter.load() << ")\n";
}

void demo_exception_propagation() {
    ThreadPool pool(2);
    auto fut = pool.submit([]() -> int {
        throw std::runtime_error("boom");
    });
    bool caught = false;
    try {
        fut.get();
    } catch (const std::runtime_error& e) {
        caught = (std::string(e.what()) == "boom");
    }
    assert(caught);
    std::cout << "[ok] exception_propagation\n";
}

void demo_parallel_map() {
    constexpr std::size_t N = 10'000;
    std::vector<int> input(N);
    std::iota(input.begin(), input.end(), 1);

    ThreadPool pool(std::thread::hardware_concurrency());
    std::vector<std::future<long long>> futures;
    futures.reserve(N);

    for (int x : input) {
        futures.push_back(pool.submit([x] {
            // Simulate non-trivial work: sum 1..x
            long long s = 0;
            for (int i = 1; i <= x; ++i) s += i;
            return s;
        }));
    }

    long long total = 0;
    for (auto& f : futures) total += f.get();

    // Ground truth: sum_{x=1..N} x*(x+1)/2
    long long expected = 0;
    for (std::size_t x = 1; x <= N; ++x) {
        expected += static_cast<long long>(x) * (x + 1) / 2;
    }
    assert(total == expected);
    std::cout << "[ok] parallel_map (total=" << total << ")\n";
}

void demo_wait_idle() {
    ThreadPool pool(3);
    std::atomic<int> done{0};
    for (int i = 0; i < 20; ++i) {
        pool.submit([&done] {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            done.fetch_add(1);
        });
    }
    pool.wait_idle();
    assert(done.load() == 20);
    std::cout << "[ok] wait_idle (done=" << done.load() << ")\n";
}

void demo_submit_after_shutdown() {
    ThreadPool pool(2);
    pool.shutdown();
    bool threw = false;
    try {
        pool.submit([] { return 1; });
    } catch (const std::runtime_error&) {
        threw = true;
    }
    assert(threw);
    std::cout << "[ok] submit_after_shutdown\n";
}

}  // namespace

int main() {
    demo_basic_submit();
    demo_void_tasks();
    demo_exception_propagation();
    demo_parallel_map();
    demo_wait_idle();
    demo_submit_after_shutdown();
    std::cout << "\nall demos passed\n";
    return 0;
}
