module;
#include <cstddef>
#include <span>
export module mediaplayer.audio:fft;

export namespace mp::audio {

/// Спектр (Hann + radix-2 FFT). in.size() — степень двойки; out — нормированные магнитуды [0..1].
void spectrum(std::span<const float> in, std::span<float> out);
} // namespace mp::audio