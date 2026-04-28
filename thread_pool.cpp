// thread_pool.cpp
#include "thread_pool.hpp"

ThreadPool::ThreadPool(std::size_t num_threads) {
    if (num_threads == 0) {
        throw std::invalid_argument("ThreadPool: num_threads must be > 0");
    }
    workers_.reserve(num_threads);
    for (std::size_t i = 0; i < num_threads; ++i) {
        workers_.emplace_back([this] { worker_loop_(); });
    }
}

ThreadPool::~ThreadPool() {
    shutdown();
}

void ThreadPool::worker_loop_() {
    for (;;) {
        std::function<void()> task;
        {
            std::unique_lock<std::mutex> lock(mtx_);
            task_available_.wait(lock, [this] {
                return stopping_ || !tasks_.empty();
            });
            if (stopping_ && tasks_.empty()) {
                return;
            }
            task = std::move(tasks_.front());
            tasks_.pop();
            ++in_flight_;
        }

        // Run outside the lock so other workers can pull tasks concurrently.
        // packaged_task captures its own exceptions into the future, so the
        // worker itself never needs to handle them.
        task();

        if (--in_flight_ == 0) {
            std::lock_guard<std::mutex> lock(mtx_);
            if (tasks_.empty()) {
                all_done_.notify_all();
            }
        }
    }
}

void ThreadPool::wait_idle() {
    std::unique_lock<std::mutex> lock(mtx_);
    all_done_.wait(lock, [this] {
        return tasks_.empty() && in_flight_.load() == 0;
    });
}

void ThreadPool::shutdown() {
    {
        std::lock_guard<std::mutex> lock(mtx_);
        if (stopping_) return;
        stopping_ = true;
    }
    task_available_.notify_all();
    for (auto& t : workers_) {
        if (t.joinable()) t.join();
    }
}

std::size_t ThreadPool::pending() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return tasks_.size();
}
