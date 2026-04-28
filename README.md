# C++ Thread Pool

A small fixed-size thread pool with a `submit(callable, args...)` API that returns
`std::future<R>`. Single header + source + demo, ~280 lines total.

## Build

```
g++ -std=c++17 -O2 -Wall -Wextra -pthread thread_pool.cpp main.cpp -o demo
./demo
```

## API

```cpp
ThreadPool pool(4);

auto f1 = pool.submit([](int a, int b) { return a + b; }, 2, 3);
auto f2 = pool.submit([] { /* void task */ });

f1.get();       // returns 5
f2.get();       // returns void
pool.wait_idle();
pool.shutdown();
```

## Design notes

- **Type-erased task queue (`std::function<void()>`)** keeps the queue homogeneous
  while `submit` stays generic; per-call results are routed through
  `std::packaged_task<R()>` and surfaced as `std::future<R>`.
- **Exceptions are captured by `packaged_task`** and rethrown on `future::get()`.
  Worker threads never need to catch them, so a misbehaving task can't bring
  down a worker.
- **Tasks run outside the queue lock**, so workers don't serialize on each
  other's execution.
- **Cooperative shutdown:** the destructor sets a stop flag, wakes all workers,
  drains the queue, then joins. `submit` after shutdown throws rather than
  silently dropping work.
- **Non-copyable, non-movable** — owning worker threads makes copy/move
  semantics ambiguous, so they're deleted explicitly rather than left implicit.
- **`wait_idle()`** uses a separate condition variable so callers can fence on
  "all submitted work finished" without tearing down the pool.

## What the demos cover

- Value-returning tasks with arguments
- Void tasks
- Exception propagation through the future
- Parallel-map over 10,000 items, result verified against a closed-form sum
- `wait_idle()` correctness under concurrent completion
- `submit` after `shutdown` throws
