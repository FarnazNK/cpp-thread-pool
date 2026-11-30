<div align="center">

# ⚙️ cpp-thread-pool

**A small, dependency-free C++17 thread pool: submit any callable, get a `std::future` back.**

[![C++17](https://img.shields.io/badge/C%2B%2B-17-blue.svg?logo=c%2B%2B)](https://en.cppreference.com/w/cpp/17)
[![Dependencies](https://img.shields.io/badge/dependencies-none-brightgreen.svg)](#-integrate-into-your-project)
[![Lines of code](https://img.shields.io/badge/size-~275%20LOC-informational.svg)](#-project-layout)
[![Platform](https://img.shields.io/badge/platform-Linux%20%7C%20macOS%20%7C%20Windows-lightgrey.svg)](#-quick-start)

[Features](#-features) •
[Quick start](#-quick-start) •
[Usage](#-usage) •
[API](#-api-reference) •
[How it works](#-how-it-works) •
[Design notes](#-design-notes) •
[Limitations](#-limitations--roadmap)

</div>

---

## ✨ Features

- 🎯 **Generic `submit(fn, args...)`** returns `std::future<R>` for any callable and return type, including `void`.
- 💥 **Exception propagation.** A throwing task rethrows on `future.get()` and never kills a worker thread.
- 🔒 **Tasks run outside the queue lock**, so workers execute in parallel instead of taking turns.
- ⏸️ **`wait_idle()`** blocks until all submitted work is finished, without shutting the pool down.
- 🛑 **Safe shutdown.** The destructor drains the queue and joins the workers. `submit` after shutdown throws instead of silently dropping work.
- 📦 **Tiny and self-contained:** one header, one source file, standard library only.

## 🚀 Quick start

```bash
git clone https://github.com/FarnazNK/cpp-thread-pool.git
cd cpp-thread-pool
g++ -std=c++17 -O2 -Wall -Wextra -pthread thread_pool.cpp main.cpp -o demo
./demo
```

Expected output:

```text
[ok] basic_submit
[ok] void_tasks (counter=100)
[ok] exception_propagation
[ok] parallel_map (total=166716670000)
[ok] wait_idle (done=20)
[ok] submit_after_shutdown

all demos passed
```

> Clang works the same way (`clang++ ...`). On MSVC, build with `/std:c++17 /EHsc`.

## 📖 Usage

### Return values and arguments

```cpp
#include "thread_pool.hpp"

ThreadPool pool(4);

auto sum   = pool.submit([](int a, int b) { return a + b; }, 2, 3);
auto greet = pool.submit([] { return std::string{"hello"}; });

std::cout << sum.get() << ' ' << greet.get() << '\n';   // 5 hello
```

### Fire-and-forget work, then wait

```cpp
std::atomic<int> done{0};
for (int i = 0; i < 100; ++i) {
    pool.submit([&done] { done.fetch_add(1); });
}
pool.wait_idle();          // all 100 tasks have finished; the pool is still usable
```

### Handling exceptions

```cpp
auto fut = pool.submit([]() -> int { throw std::runtime_error("boom"); });

try {
    fut.get();
} catch (const std::runtime_error& e) {
    std::cerr << "task failed: " << e.what() << '\n';   // task failed: boom
}
```

### Parallel map

```cpp
ThreadPool pool(std::max(1u, std::thread::hardware_concurrency()));

std::vector<std::future<long long>> results;
for (int x : input) {
    results.push_back(pool.submit([x] { return expensive(x); }));
}

long long total = 0;
for (auto& f : results) total += f.get();
```

## 📚 API reference

| Member | Description |
|---|---|
| `explicit ThreadPool(std::size_t n)` | Starts `n` worker threads. Throws `std::invalid_argument` if `n == 0`. |
| `~ThreadPool()` | Calls `shutdown()`: finishes queued tasks, then joins all workers. |
| `std::future<R> submit(F&& fn, Args&&... args)` | Queues `fn(args...)` and returns a future for its result. Throws `std::runtime_error` after shutdown. |
| `void wait_idle()` | Blocks until the queue is empty and no task is running. Call it from a non-worker thread. |
| `void shutdown()` | Stops accepting work, drains the queue and joins workers. Idempotent. |
| `std::size_t pending() const` | Number of tasks queued but not yet started. |
| `std::size_t size() const noexcept` | Number of worker threads. |

`ThreadPool` is **non-copyable and non-movable**.

## 🔍 How it works

```mermaid
flowchart LR
    C["Caller<br/>submit(fn, args...)"] -->|wrap in packaged_task| Q[("FIFO task queue<br/>std::function&lt;void()&gt;")]
    C -. returns .-> F["std::future&lt;R&gt;"]
    Q -->|notify_one| W1[Worker 1]
    Q --> W2[Worker 2]
    Q --> W3[Worker N]
    W1 & W2 & W3 -->|result or exception| F
    W1 & W2 & W3 -->|last task done| I["all_done_ cv → wait_idle()"]
```

1. `submit` binds the callable and its arguments into a `std::packaged_task<R()>`, takes its future, and pushes a type-erased `std::function<void()>` onto the queue.
2. An idle worker wakes on the `task_available_` condition variable, pops the task under the lock, then **releases the lock** before running it.
3. The `packaged_task` stores either the return value or the thrown exception in the shared state, so the caller's `future.get()` sees one or the other.
4. When the in-flight counter drops to zero and the queue is empty, the worker signals `all_done_`, which releases any `wait_idle()` callers.

## 🧠 Design notes

- **Type-erased task queue (`std::function<void()>`).** The queue holds a single element type while `submit` stays fully generic. Each call's result is routed through `std::packaged_task<R()>` and returned as `std::future<R>`.
- **`packaged_task` captures exceptions** and rethrows them on `future::get()`. Workers never need a `try/catch`, so a misbehaving task can't take down a worker.
- **Tasks run outside the queue lock**, so workers don't serialize on each other's execution.
- **Cooperative shutdown.** A stop flag is set, all workers are woken, the remaining queue is drained, and then the threads are joined. `submit` after shutdown throws instead of silently dropping work.
- **Non-copyable and non-movable.** Owning worker threads makes copy and move semantics ambiguous, so they are deleted explicitly instead of being left implicit.
- **`wait_idle()` has its own condition variable**, so callers can wait for "all submitted work is finished" without tearing down the pool.

## 🗂 Project layout

```text
.
├── thread_pool.hpp   # class declaration + templated submit()
├── thread_pool.cpp   # constructor, worker loop, wait_idle, shutdown
└── main.cpp          # self-checking demos (asserts)
```

### What the demos cover

| Demo | Verifies |
|---|---|
| `basic_submit` | Value-returning tasks with arguments |
| `void_tasks` | 100 `void` tasks all run exactly once |
| `exception_propagation` | A thrown exception reaches `future.get()` |
| `parallel_map` | 10,000 tasks, checked against a closed-form sum |
| `wait_idle` | `wait_idle()` returns only after all tasks complete |
| `submit_after_shutdown` | `submit` throws once the pool is shut down |

> The demos use `assert`, so build **without** `-DNDEBUG` for the checks to run.

## 🧩 Integrate into your project

Copy `thread_pool.hpp` and `thread_pool.cpp` into your source tree and link against your platform's threads library.

**CMake:**

```cmake
find_package(Threads REQUIRED)
add_library(thread_pool STATIC thread_pool.cpp)
target_compile_features(thread_pool PUBLIC cxx_std_17)
target_link_libraries(thread_pool PUBLIC Threads::Threads)

target_link_libraries(your_app PRIVATE thread_pool)
```

## ⚠️ Limitations & roadmap

This pool is intentionally simple. Things it does **not** do (yet):

- [ ] Work stealing or per-thread queues: a single mutex guards one shared queue, which can become a bottleneck for very small tasks.
- [ ] Task priorities or cancellation.
- [ ] Bounded queue / back-pressure: the queue grows without limit.
- [ ] Dynamic resizing of the worker count.
- [ ] Unit test framework, sanitizer CI and benchmarks.

Things to keep in mind:

- Don't call `wait_idle()` or `shutdown()` from inside a task. A worker would wait for itself and deadlock.
- `std::thread::hardware_concurrency()` may return `0`, so clamp it (`std::max(1u, ...)`) before passing it to the constructor.

## 🤝 Contributing

Issues and pull requests are welcome. Before submitting a PR, please make sure the demo builds cleanly with `-Wall -Wextra` and passes, ideally also under ThreadSanitizer:

```bash
g++ -std=c++17 -g -fsanitize=thread -pthread thread_pool.cpp main.cpp -o demo_tsan && ./demo_tsan
```

---

<div align="center">
If this was useful, consider giving the repo a ⭐
</div>
