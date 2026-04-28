// thread_pool.hpp
// A fixed-size thread pool that accepts arbitrary callables and returns futures.
// Tasks are dispatched FIFO from an internal queue. Workers block on a condition
// variable when idle. Shutdown is cooperative: pending tasks complete, then
// workers exit. The pool is non-copyable and non-movable to keep ownership of
// worker threads unambiguous.

#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <queue>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

class ThreadPool {
public:
    explicit ThreadPool(std::size_t num_threads);
    ~ThreadPool();

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;
    ThreadPool(ThreadPool&&) = delete;
    ThreadPool& operator=(ThreadPool&&) = delete;

    // Submit a callable. Returns a future for the result.
    // Throws std::runtime_error if the pool has been shut down.
    template <typename F, typename... Args>
    auto submit(F&& fn, Args&&... args)
        -> std::future<typename std::invoke_result_t<F, Args...>>;

    // Block until every queued and in-flight task has finished.
    // Safe to call from any non-worker thread.
    void wait_idle();

    // Stop accepting work and join all workers. Idempotent.
    void shutdown();

    std::size_t pending() const;
    std::size_t size() const noexcept { return workers_.size(); }

private:
    void worker_loop_();

    std::vector<std::thread>          workers_;
    std::queue<std::function<void()>> tasks_;

    mutable std::mutex      mtx_;
    std::condition_variable task_available_;
    std::condition_variable all_done_;

    std::atomic<std::size_t> in_flight_{0};
    bool                     stopping_{false};
};

template <typename F, typename... Args>
auto ThreadPool::submit(F&& fn, Args&&... args)
    -> std::future<typename std::invoke_result_t<F, Args...>> {
    using R = typename std::invoke_result_t<F, Args...>;

    auto task = std::make_shared<std::packaged_task<R()>>(
        [fn = std::forward<F>(fn),
         args_tuple = std::make_tuple(std::forward<Args>(args)...)]() mutable -> R {
            return std::apply(std::move(fn), std::move(args_tuple));
        });

    std::future<R> fut = task->get_future();
    {
        std::lock_guard<std::mutex> lock(mtx_);
        if (stopping_) {
            throw std::runtime_error("ThreadPool: submit after shutdown");
        }
        tasks_.emplace([task]() { (*task)(); });
    }
    task_available_.notify_one();
    return fut;
}
