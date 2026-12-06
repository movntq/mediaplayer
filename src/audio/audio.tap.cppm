module;
#include <algorithm>
#include <cstdint>
#include <mutex>
#include <span>
#include <vector>
export module mediaplayer.audio:tap;

export namespace mp::audio {

/// Ограниченный по памяти tap PCM для визуализаций: последние kN моно-сэмплов.
/// Пишется audio-render потоком, читается GUI-таймером.
class VisualizationTap {
public:
  static constexpr std::size_t kN = 1024;
  void push(std::span<const std::int16_t> interleaved, int channels) {
    if (channels <= 0) return;
    std::lock_guard lk(m_);
    for (std::size_t i = 0; i + static_cast<std::size_t>(channels) <= interleaved.size(); i += static_cast<std::size_t>(channels)) {
      float s = 0.f;
      for (int c = 0; c < channels; ++c) s += static_cast<float>(interleaved[i + static_cast<std::size_t>(c)]);
      ring_[pos_] = s / static_cast<float>(channels) / 32768.f;
      pos_ = (pos_ + 1) % kN;
      filled_ = std::min(kN, filled_ + 1);
    }
  }
  /// Копирует последние out.size() сэмплов в хронологическом порядке (недостающее — нули слева).
  void snapshot(std::span<float> out) const {
    std::lock_guard lk(m_);
    const std::size_t n = std::min(out.size(), kN);
    const std::size_t avail = std::min(filled_, n);
    std::fill(out.begin(), out.end(), 0.f);
    for (std::size_t i = 0; i < avail; ++i)
      out[out.size() - avail + i] = ring_[(pos_ + kN - avail + i) % kN];
  }
  void reset() { std::lock_guard lk(m_); pos_ = filled_ = 0; std::fill(ring_.begin(), ring_.end(), 0.f); }
private:
  mutable std::mutex m_;
  std::vector<float> ring_ = std::vector(kN, 0.f);
  std::size_t pos_ = 0, filled_ = 0;
};
} // namespace mp::audio