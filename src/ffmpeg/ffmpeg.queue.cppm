module;
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <mutex>
#include <stop_token>
#include <utility>
#include <chrono>
#include <concepts>
/// @file Bounded packet/frame queues: backpressure, учёт байтов, serial для seek, безопасное закрытие.
export module mediaplayer.ffmpeg:queue;

export namespace mp::ffmpeg {

/// Инварианты: bytes_ == сумма item.bytes; push блокируется при переполнении (backpressure);
/// close()/stop_token/abort гарантированно пробуждают ожидающих (poll 20 мс — нет потерянных wakeup).
template <std::move_constructible T>
class BoundedQueue {
public:
  struct Item { T value{}; int serial = 0; std::size_t bytes = 0; };
  BoundedQueue(std::size_t maxCount, std::size_t maxBytes) : maxCount_(maxCount), maxBytes_(maxBytes) {}

  bool push(T v, int serial, std::size_t bytes, std::stop_token st,
            const std::function<bool()>& abort = {}) {
    std::unique_lock lk(m_);
    for (;;) {
      if (closed_ || st.stop_requested() || (abort && abort())) return false;
      if (q_.size() < maxCount_ && (bytes_ + bytes <= maxBytes_ || q_.empty())) {
        bytes_ += bytes;
        q_.push_back(Item{std::move(v), serial, bytes});
        cv_.notify_all();
        return true;
      }
      cv_.wait_for(lk, std::chrono::milliseconds(20));
    }
  }
  bool pop(Item& out, std::stop_token st) {
    std::unique_lock lk(m_);
    for (;;) {
      if (!q_.empty()) {
        out = std::move(q_.front());
        q_.pop_front();
        bytes_ -= out.bytes;
        cv_.notify_all();
        return true;
      }
      if (closed_ || st.stop_requested()) return false;
      cv_.wait_for(lk, std::chrono::milliseconds(20));
    }
  }
  void close() { { std::lock_guard lk(m_); closed_ = true; } cv_.notify_all(); }
  void clear() { { std::lock_guard lk(m_); q_.clear(); bytes_ = 0; } cv_.notify_all(); }
  void reopen() { { std::lock_guard lk(m_); q_.clear(); bytes_ = 0; closed_ = false; } cv_.notify_all(); }
  std::size_t size() const { std::lock_guard lk(m_); return q_.size(); }
private:
  mutable std::mutex m_;
  std::condition_variable cv_;
  std::deque<Item> q_;
  std::size_t maxCount_, maxBytes_, bytes_ = 0;
  bool closed_ = false;
};
} // namespace mp::ffmpeg