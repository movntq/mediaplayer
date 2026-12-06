module;
#include <QImageReader>
#include <QImage>
#include <QSize>
#include <QString>
#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <list>
#include <optional>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>
module mediaplayer.artwork;
import mediaplayer.domain;
import mediaplayer.metadata;

namespace mp::artwork {
namespace fs = std::filesystem;

namespace {
Image toImage(const QImage& src) {
  const QImage img = src.convertToFormat(QImage::Format_RGBA8888);
  Image out;
  out.width = img.width();
  out.height = img.height();
  out.rgba.resize(static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height) * 4);
  for (int y = 0; y < out.height; ++y)
    std::memcpy(out.rgba.data() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(out.width) * 4),
                img.constScanLine(y), static_cast<std::size_t>(out.width) * 4);
  return out;
}
} // namespace

domain::Result<Image> loadArtworkFile(const fs::path& file) {
  std::error_code ec;
  const auto size = fs::file_size(file, ec);
  if (ec || size > metadata::kMaxArtworkBytes)
    return domain::fail<Image>(domain::ErrorCode::Artwork, "Artwork file missing or > 16 MiB");
  QImageReader reader(QString::fromUtf8(file.string().c_str()));
  reader.setAllocationLimit(128);
  const QSize sz = reader.size();
  if (sz.isValid() && (sz.width() > metadata::kMaxArtworkDim || sz.height() > metadata::kMaxArtworkDim))
    return domain::fail<Image>(domain::ErrorCode::Artwork, "Artwork dimensions > 8192");
  QImage img = reader.read();
  if (img.isNull())
    return domain::fail<Image>(domain::ErrorCode::Artwork, "Cannot decode image: " + file.string());
  return toImage(img);
}

std::optional<Image> ArtworkCache::get(const fs::path& file) {
  std::error_code ec;
  const auto canon = fs::weakly_canonical(file, ec).string();
  const auto mt = fs::last_write_time(file, ec);
  const std::string key = canon + "|" + std::to_string(mt.time_since_epoch().count());
  const auto it = index_.find(key);
  if (it != index_.end()) {
    lru_.splice(lru_.begin(), lru_, it->second);
    return it->second->img;
  }
  auto img = loadArtworkFile(file);
  if (!img) return std::nullopt;
  const std::int64_t bytes = static_cast<std::int64_t>(img->rgba.size());
  if (bytes > budget_) return *img;
  lru_.push_front(Entry{key, *img, bytes});
  index_[key] = lru_.begin();
  used_ += bytes;
  evict();
  return *img;
}

void ArtworkCache::evict() {
  while (used_ > budget_ && !lru_.empty()) {
    auto& back = lru_.back();
    used_ -= back.bytes;
    index_.erase(back.key);
    lru_.pop_back();
  }
}
void ArtworkCache::setBudget(std::int64_t bytes) { budget_ = std::max<std::int64_t>(1 << 20, bytes); evict(); }
void ArtworkCache::clear() { lru_.clear(); index_.clear(); used_ = 0; }

std::vector<fs::path> findArtworkCandidates(const fs::path& dir) {
  std::vector<fs::path> preferred, others;
  std::error_code ec;
  if (!fs::is_directory(dir, ec)) return {};
  for (const auto& e : fs::directory_iterator(dir, fs::directory_options::none, ec)) {
    if (ec) break;
    if (!e.is_regular_file(ec) || e.is_symlink(ec)) continue;
    std::string ext = e.path().extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (ext != ".jpg" && ext != ".jpeg" && ext != ".png" && ext != ".webp" && ext != ".bmp") continue;
    std::string stem = e.path().stem().string();
    std::transform(stem.begin(), stem.end(), stem.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (stem.starts_with("cover") || stem.starts_with("front") || stem.starts_with("folder") ||
        stem.starts_with("albumart"))
      preferred.push_back(e.path());
    else if (others.size() < 200)
      others.push_back(e.path());
  }
  preferred.insert(preferred.end(), others.begin(), others.end());
  return preferred;
}
} // namespace mp::artwork