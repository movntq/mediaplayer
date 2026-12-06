module;
#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <set>
#include <string>
#include <system_error>
#include <vector>
module mediaplayer.playlist;
import mediaplayer.domain;

namespace mp::playlist {
namespace fs = std::filesystem;

bool isMediaFile(const fs::path& p) {
  static constexpr std::array exts{".mp3", ".flac", ".ogg", ".oga", ".opus", ".m4a", ".mp4",
                                   ".mkv", ".webm", ".wav", ".aac", ".wma", ".avi", ".mov", ".mka"};
  std::string e = p.extension().string();
  std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return std::find(exts.begin(), exts.end(), e) != exts.end();
}

domain::Result<std::vector<fs::path>> scanFolder(const fs::path& root) {
  std::error_code ec;
  const auto canon = fs::weakly_canonical(root, ec);
  if (ec || !fs::is_directory(canon, ec))
    return domain::fail<std::vector<fs::path>>(domain::ErrorCode::FileNotFound,
                                               "Not a directory: " + root.string());
  std::vector<fs::path> out;
  std::set<fs::path> visited;
  visited.insert(canon);
  // directory_options::none — не следуем по symlink-каталогам: циклы невозможны.
  fs::recursive_directory_iterator it(canon, fs::directory_options::none, ec), end;
  for (; !ec && it != end; it.increment(ec)) {
    if (it.depth() > 64) { it.disable_recursion_pending(); continue; }
    const auto& entry = *it;
    if (entry.is_symlink(ec)) continue; // symlink-файлы тоже пропускаем (path traversal)
    if (entry.is_regular_file(ec) && isMediaFile(entry.path())) out.push_back(entry.path());
    if (out.size() > 100000) break; // лимит памяти
  }
  std::sort(out.begin(), out.end());
  return out;
}

int PlaylistStore::addPaths(const std::vector<fs::path>& paths) {
  std::set<std::string> known;
  for (const auto& t : tracks_) {
    std::error_code ec;
    known.insert(fs::weakly_canonical(t.path, ec).string());
  }
  int added = 0;
  for (const auto& p : paths) {
    if (!isMediaFile(p)) continue;
    std::error_code ec;
    const auto key = fs::weakly_canonical(p, ec).string();
    if (ec || known.contains(key)) continue;
    known.insert(key);
    domain::Track t;
    t.path = p;
    t.size = static_cast<std::int64_t>(fs::file_size(p, ec));
    if (ec) t.size = 0;
    t.available = fs::exists(p, ec) && !ec;
    tracks_.push_back(std::move(t));
    ++added;
  }
  return added;
}

void PlaylistStore::clear() { tracks_.clear(); }

void PlaylistStore::removeAt(const std::vector<int>& indices) {
  std::vector<int> sorted = indices;
  std::sort(sorted.rbegin(), sorted.rend());
  for (int i : sorted)
    if (i >= 0 && i < static_cast<int>(tracks_.size())) tracks_.erase(tracks_.begin() + i);
}

void PlaylistStore::refreshAvailability() {
  for (auto& t : tracks_) {
    std::error_code ec;
    t.available = fs::is_regular_file(t.path, ec) && !ec;
    if (t.available) t.size = static_cast<std::int64_t>(fs::file_size(t.path, ec));
  }
}

int PlaylistStore::indexOf(const fs::path& p) const {
  std::error_code ec;
  const auto key = fs::weakly_canonical(p, ec).string();
  for (std::size_t i = 0; i < tracks_.size(); ++i) {
    std::error_code ec2;
    if (fs::weakly_canonical(tracks_[i].path, ec2).string() == key) return static_cast<int>(i);
  }
  return -1;
}
} // namespace mp::playlist
