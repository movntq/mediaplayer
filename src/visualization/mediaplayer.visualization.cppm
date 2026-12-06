module;
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
/// @file mediaplayer.visualization — движок Lua-визуализаций: hot reload, профили,
/// изоляция ошибок скрипта от воспроизведения.
export module mediaplayer.visualization;
export import :draw;
export import :sandbox;
export import :scripts;
import mediaplayer.domain;
import mediaplayer.audio;

export namespace mp::visualization {

class VisualizationEngine {
public:
  VisualizationEngine();
  /// Hot reload: новый sandbox собирается вне锁, затем атомарная замена. Ошибка — старый скрипт жив.
  domain::Result<void> setScript(const std::string& script);
  /// render() никогда не бросает и не влияет на playback: при ошибке — встроенный fallback.
  DrawList render(const VizInput& input);
  std::string lastError() const;
private:
  DrawList fallback(const VizInput& input) const;
  mutable std::mutex m_;
  std::unique_ptr<LuaSandbox> sandbox_;
  std::string lastError_;
  int errorStreak_ = 0;
};

struct Profile { std::string name; std::string script; };
/// Имена профилей санитизируются ([A-Za-z0-9 _-]) — защита от path traversal.
domain::Result<std::vector<std::string>> listProfiles(const std::filesystem::path& dir);
domain::Result<Profile> loadProfile(const std::filesystem::path& dir, const std::string& name);
domain::Result<void> saveProfile(const std::filesystem::path& dir, const Profile& profile);
bool isBuiltinProfile(const std::string& name);
std::string builtinScript(const std::string& name);
} // namespace mp::visualization