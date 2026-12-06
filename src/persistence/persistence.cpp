module;
#include <QFile>
#include <QSaveFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <list>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>
module mediaplayer.persistence;
import mediaplayer.domain;

namespace mp::persistence {
namespace fs = std::filesystem;
namespace dom = domain;

namespace {
QString qs(const std::string& s) { return QString::fromUtf8(s); }
std::string u8(const QString& s) { return s.toUtf8().toStdString(); }
dom::Result<void> writeJson(const fs::path& file, const QJsonObject& o) {
  std::error_code ec;
  fs::create_directories(file.parent_path(), ec);
  QSaveFile f(qs(file.string()));
  if (!f.open(QIODevice::WriteOnly)) return dom::fail<void>(dom::ErrorCode::Io, "Cannot write " + file.string());
  f.write(QJsonDocument(o).toJson());
  if (!f.commit()) return dom::fail<void>(dom::ErrorCode::Io, "Commit failed " + file.string());
  return {};
}
} // namespace

dom::Result<AppSettings> loadSettings(const fs::path& file) {
  AppSettings s;
  QFile f(qs(file.string()));
  if (!f.exists()) return s;
  if (!f.open(QIODevice::ReadOnly)) return dom::fail<AppSettings>(dom::ErrorCode::Io, "Cannot read settings");
  const auto doc = QJsonDocument::fromJson(f.readAll());
  if (!doc.isObject() || doc.object().value("version").toInt() != 1)
    return dom::fail<AppSettings>(dom::ErrorCode::Settings, "Bad settings file");
  const auto o = doc.object();
  s.theme = static_cast<dom::Theme>(o.value("theme").toInt());
  s.locale = u8(o.value("locale").toString("system"));
  s.volume = o.value("volume").toDouble(1.0);
  s.muted = o.value("muted").toBool();
  s.speed = o.value("speed").toDouble(1.0);
  s.repeat = static_cast<dom::RepeatMode>(o.value("repeat").toInt());
  s.hwDecode = o.value("hwDecode").toBool();
  s.resumePosition = o.value("resumePosition").toBool(true);
  s.artworkCacheBytes = static_cast<std::int64_t>(o.value("artworkCacheBytes").toDouble(static_cast<double>(64 << 20)));
  s.visualizationProfile = u8(o.value("visualizationProfile").toString("spectrum"));
  return s;
}

dom::Result<void> saveSettings(const fs::path& file, const AppSettings& s) {
  QJsonObject o;
  o["version"] = 1;
  o["theme"] = static_cast<int>(s.theme);
  o["locale"] = qs(s.locale);
  o["volume"] = s.volume;
  o["muted"] = s.muted;
  o["speed"] = s.speed;
  o["repeat"] = static_cast<int>(s.repeat);
  o["hwDecode"] = s.hwDecode;
  o["resumePosition"] = s.resumePosition;
  o["artworkCacheBytes"] = static_cast<double>(s.artworkCacheBytes);
  o["visualizationProfile"] = qs(s.visualizationProfile);
  return writeJson(file, o);
}

void PositionStore::touch(const std::string& key) const {
  order_.remove(key);
  order_.push_front(key);
  while (order_.size() > kMax) {
    pos_.erase(order_.back());
    order_.pop_back();
  }
}

void PositionStore::remember(const std::string& path, double sec, double duration) {
  if (sec < 5.0 || (duration > 0 && sec > duration - 10.0)) {
    pos_.erase(path);
    order_.remove(path);
    return;
  }
  pos_[path] = sec;
  touch(path);
}

double PositionStore::recall(const std::string& path) const {
  const auto it = pos_.find(path);
  if (it == pos_.end()) return 0.0;
  touch(path);
  return it->second;
}

dom::Result<void> PositionStore::load(const fs::path& file) {
  QFile f(qs(file.string()));
  if (!f.exists()) return {};
  if (!f.open(QIODevice::ReadOnly)) return dom::fail<void>(dom::ErrorCode::Io, "Cannot read positions");
  const auto doc = QJsonDocument::fromJson(f.readAll());
  if (!doc.isObject() || doc.object().value("version").toInt() != 1) return {}; // повреждено -> начинаем заново
  const auto o = doc.object().value("positions").toObject();
  for (auto it = o.begin(); it != o.end(); ++it) {
    pos_[u8(it.key())] = it.value().toDouble();
    order_.push_back(u8(it.key()));
  }
  return {};
}

dom::Result<void> PositionStore::save(const fs::path& file) const {
  QJsonObject positions;
  for (const auto& [k, v] : pos_) positions[qs(k)] = v;
  QJsonObject o;
  o["version"] = 1;
  o["positions"] = positions;
  return writeJson(file, o);
}
} // namespace mp::persistence
