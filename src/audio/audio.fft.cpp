module;
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <span>
#include <vector>
module mediaplayer.audio;

namespace mp::audio {
void spectrum(std::span<const float> in, std::span<float> out) {
  const std::size_t n = in.size();
  if (n < 2 || (n & (n - 1)) != 0) { std::ranges::fill(out, 0.F); return; }
  std::vector<std::complex<float>> a(n);
  for (std::size_t i = 0; i < n; ++i) {
    const float w = 0.5F * (1.F - std::cos(2.F * std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(n - 1)));
    a[i] = in[i] * w;
  }
  for (std::size_t i = 1, j = 0; i < n; ++i) {
    std::size_t bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) std::swap(a[i], a[j]);
  }
  for (std::size_t len = 2; len <= n; len <<= 1) {
    const float ang = -2.f * std::numbers::pi_v<float> / static_cast<float>(len);
    const std::complex wl(std::cos(ang), std::sin(ang));
    for (std::size_t i = 0; i < n; i += len) {
      std::complex w(1.f, 0.f);
      for (std::size_t k = 0; k < len / 2; ++k) {
        const auto u = a[i + k], v = a[i + k + len / 2] * w;
        a[i + k] = u + v; a[i + k + len / 2] = u - v; w *= wl;
      }
    }
  }
  for (std::size_t i = 0; i < out.size() && i < n / 2; ++i)
    out[i] = std::min(1.F, std::abs(a[i]) * 4.F / static_cast<float>(n));
}
} // namespace mp::audio
