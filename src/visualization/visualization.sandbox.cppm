module;
#include <cstddef>
#include <span>
#include <string>
export module mediaplayer.visualization:sandbox;
import mediaplayer.domain;
import :draw;

export namespace mp::visualization {

struct LuaLimits {
  std::size_t memoryBytes = 8u << 20;   ///< Жёсткий лимит аллокатора.
  long long instructions = 2'000'000;   ///< Instruction budget на один вызов draw().
  int wallMs = 10;                      ///< Стенное время на вызов.
};

struct VizInput {
  double time = 0, duration = 0, level = 0;
  int width = 0, height = 0;
  bool playing = false;
  std::span<const float> waveform;   ///< 512 моно-сэмплов [-1..1]
  std::span<const float> spectrum;   ///< 64 нормированных полосы [0..1]
};

/// Песочница Lua 5.4/5.5: без io/os/package/debug/dofile/loadfile/string.dump,
/// load только в текстовом режиме, лимиты памяти/инструкций/времени.
/// Не потокобезопасен: один экземпляр используется одним потоком (GUI).
class LuaSandbox {
public:
  explicit LuaSandbox(LuaLimits limits = {});
  ~LuaSandbox();
  LuaSandbox(const LuaSandbox&) = delete;
  LuaSandbox& operator=(const LuaSandbox&) = delete;
  /// Компилирует и исполняет скрипт; требует глобальную функцию draw(input).
  domain::Result<void> load(const std::string& script);
  domain::Result<DrawList> callDraw(const VizInput& input);
  std::string capturedPrint() const;
private:
  struct Impl;
  Impl* impl_;
};
} // namespace mp::visualization
