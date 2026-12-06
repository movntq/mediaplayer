module;
#include <algorithm>
#include <cstddef>
#include <mutex>
#include <span>
#include <vector>
export module mediaplayer.audio:ring;

export namespace mp::audio {

/// Потокобезопасный SPSC-ринг PCM (mutex; короткая критическая секция).
/// Инвариант: used_ <= capacity; write/read никогда не блокируются.
class AudioRingBuffer {
public:
  explicit AudioRingBuffer(std::size_t capacity) : buf_(capacity) {}
  std::size_t write(std::span<const std::byte> in) {
    std::lock_guard lk(m_);
    const std::size_t n = std::min(in.size(), buf_.size() - used_);
    for (std::size_t i = 0; i < n; ++i) buf_[(w_ + i) % buf_.size()] = in[i];
    w_ = (w_ + n) % buf_.size(); used_ += n;
    return n;
  }
  std::size_t read(std::span<std::byte> out) {
    std::lock_guard lk(m_);
    const std::size_t n = std::min(out.size(), used_);
    for (std::size_t i = 0; i < n; ++i) out[i] = buf_[(r_ + i) % buf_.size()];
    r_ = (r_ + n) % buf_.size(); used_ -= n;
    return n;
  }
  std::size_t used() const { std::lock_guard lk(m_); return used_; }
  std::size_t capacity() const { return buf_.size(); }
  void reset() { std::lock_guard lk(m_); r_ = w_ = used_ = 0; }
private:
  mutable std::mutex m_;
  std::vector<std::byte> buf_;
  std::size_t r_ = 0, w_ = 0, used_ = 0;
};
} // namespace mp::audio