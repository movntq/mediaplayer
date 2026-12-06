module;
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
/// @file mediaplayer.playlist — хранение, сканирование, форматы JSON/M3U/M3U8/PLS.
export module mediaplayer.playlist;
import mediaplayer.domain;

export namespace mp::playlist {

/// Хранилище треков. Дубликаты отсекаются по weakly_canonical пути.
class PlaylistStore {
public:
  /// Добавляет файлы; возвращает число фактически добавленных (без дубликатов).
  int addPaths(const std::vector<std::filesystem::path>& paths);
  void clear();
  void removeAt(const std::vector<int>& indices);
  void refreshAvailability();
  void refreshMetadata(int index);
  int indexOf(const std::filesystem::path& p) const;
  const std::vector<domain::Track>& tracks() const { return tracks_; }
  std::vector<domain::Track>& tracks() { return tracks_; }
private:
  std::vector<domain::Track> tracks_;
};

/// Рекурсивное сканирование: без следования по symlink-каталогам (защита от циклов),
/// лимит глубины 64, whitelist расширений, visited-set канонических каталогов.
domain::Result<std::vector<std::filesystem::path>> scanFolder(const std::filesystem::path& root);
bool isMediaFile(const std::filesystem::path& p);

enum class PlaylistFormat { Json, M3u, Pls };
domain::Result<PlaylistFormat> formatForPath(const std::filesystem::path& p);
domain::Result<std::vector<domain::Track>> loadPlaylist(const std::filesystem::path& file);
domain::Result<void> savePlaylist(const std::filesystem::path& file,
                                  const std::vector<domain::Track>& tracks);
} // namespace mp::playlist