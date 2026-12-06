module;
#include <atomic>
#include <chrono>
export module mediaplayer.audio:clock;

export namespace mp::audio {

/// Audio master clock: mediaTime = basePts + (processedUs - baseUs) * speed.
/// processedUs — счётчик реально проигранных микросекунд устройства (QAudioSink).
struct AudioClock {
  std::atomic<double> basePts{0.0}, speed{1.0};
  std::atomic<long long> baseUs{0};
  void reset(double pts, long long us) { basePts = pts; baseUs = us; }
  double at(long long us) const {
    return basePts + static_cast<double>(us - baseUs) * 1e-6 * speed.load();
  }
};

/// Часы для потоков без аудио: монотонные, с паузой и скоростью.
struct WallClock {
  using C = std::chrono::steady_clock;
  std::atomic<double> base{0.0}, speed{1.0}, frozen{0.0};
  std::atomic<bool> paused{false};
  C::time_point origin = C::now();
  void reset(double pts) { base = pts; origin = C::now(); frozen = 0.0; }
  void pause() { if (!paused.exchange(true)) frozen = at(); }
  void resume() { if (paused.exchange(false)) { base = frozen.load(); origin = C::now(); } }
  double at() const {
    return paused ? frozen.load()
                  : base + std::chrono::duration<double>(C::now() - origin).count() * speed.load();
  }
};
} // namespace mp::audio