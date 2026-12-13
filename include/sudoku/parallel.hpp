#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <exception>
#include <mutex>
#include <thread>
#include <vector>

namespace sudoku {

// Results of f(0), ..., f(n - 1), in order, computed on every core.
template <typename F>
auto parallelMap(std::size_t n, const F& f) {
  std::vector<decltype(f(std::size_t{}))> results(n);
  std::atomic<std::size_t> next{0};
  std::exception_ptr failure;
  std::mutex failureLock;
  const auto work = [&] {
    try {
      for (std::size_t i; (i = next++) < n;) results[i] = f(i);
    } catch (...) {
      const std::lock_guard lock(failureLock);
      failure = std::current_exception();
      next = n;
    }
  };
  std::vector<std::thread> pool;
  const std::size_t width = std::max(1u, std::thread::hardware_concurrency());
  for (std::size_t i = 0; i < std::min(width, n); ++i) pool.emplace_back(work);
  for (auto& thread : pool) thread.join();
  if (failure) std::rethrow_exception(failure);
  return results;
}

}  // namespace sudoku
