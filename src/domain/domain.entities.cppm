module;
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
export module mediaplayer.domain:entities;
import :errors;

export namespace mp::domain {

/// Запись плейлиста. Владеет только значениями; доступность обновляется PlaylistStore.
struct Track {
  std::filesystem::path path;
  std::int64_t size = 0;
  double duration = 0.0;
  std::string title, artist, album, genre;
  int year = 0, trackNo = 0;
  bool available = true;
  bool hasArtwork = false;
  std::string displayName() const {
    return title.empty() ? path.filename().string() : title;
  }
};

struct TagData {
  std::string title, artist, album, genre, comment;
  int year = 0, trackNo = 0;
};

/// Обложка: MIME + байты + тип (ID3v2-совместимая строка).
struct Picture {
  std::string mime = "image/jpeg";
  std::string description;
  std::string pictureType = "Front Cover";
  std::vector<std::uint8_t> data;
};

struct MediaInfo {
  double duration = 0.0;
  bool hasAudio = false, hasVideo = false;
  int width = 0, height = 0;
};

enum class RepeatMode { Off, All, One };
enum class PlaybackState { Stopped, Playing, Paused };
enum class Theme { System, Light, Dark };
} // namespace mp::domain