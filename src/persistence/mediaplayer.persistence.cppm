module;
#include <cstdint>
#include <filesystem>
#include <list>
#include <string>
#include <unordered_map>
/// @file mediaplayer.persistence — versioned JSON: настройки и позиции треков (QSaveFile, атомарно).
export module mediaplayer.persistence;
import mediaplayer.domain;

export namespace mp::persistence {

struct AppSettings {
  domain::Theme theme = domain::Theme::System;
  std::string locale = "system"; ///< system | en | ru
  double volume = 1.0;
  bool muted = false;
  double speed = 1.0;
  domain::RepeatMode repeat = domain::RepeatMode::Off;
  bool hwDecode = false;
  bool resumePosition = true;
  std::int64_t artworkCacheBytes = 64 << 20;
  std::string visualizationProfile = "spectrum";
};

domain::Result<AppSettings> loadSettings(const std::filesystem::path& file); ///< Нет файла -> дефолты.
domain::Result<void> saveSettings(const std::filesystem::path& file, const AppSettings& s);

/// LRU-хранилище позиций (≤1000 записей): remember/recall/remove.
class PositionStore {
public:
  void remember(const std::string& path, double seconds, double duration);
  double recall(const std::string& path) const;
  domain::Result<void> load(const std::filesystem::path& file);
  domain::Result<void> save(const std::filesystem::path& file) const;
private:
  static constexpr std::size_t kMax = 1000;
  mutable std::list<std::string> order_;
  mutable std::unordered_map<std::string, double> pos_;
  void touch(const std::string& key) const;
};
} // namespace mp::persistence