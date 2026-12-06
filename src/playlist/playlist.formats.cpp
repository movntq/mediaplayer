module;
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QFile>
#include <QSaveFile>
#include <QFileInfo>
#include <algorithm>
#include <expected>
#include <QRegularExpression>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>
module mediaplayer.playlist;
import mediaplayer.domain;

namespace mp::playlist {
namespace fs = std::filesystem;
using domain::Track;

domain::Result<PlaylistFormat> formatForPath(const fs::path& p) {
  std::string e = p.extension().string();
  std::ranges::transform(e, e.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  if (e == ".json") return PlaylistFormat::Json;
  if (e == ".m3u" || e == ".m3u8") return PlaylistFormat::M3u;
  if (e == ".pls") return PlaylistFormat::Pls;
  return domain::fail<PlaylistFormat>(domain::ErrorCode::Playlist, "Unknown playlist format: " + e);
}

namespace {
QString qstr(const std::string& s) { return QString::fromUtf8(s); }
std::string u8(const QString& s) { return s.toUtf8().toStdString(); }
fs::path resolveEntry(const fs::path& base, const std::string& entry) {
  fs::path p(entry);
  if (p.is_absolute()) return p;
  std::error_code ec;
  return fs::weakly_canonical(base / p, ec); // относительные записи — только от каталога плейлиста
}
domain::Result<QString> readText(const fs::path& file) {
  QFile f(qstr(file.string()));
  if (!f.open(QIODevice::ReadOnly))
    return domain::fail<QString>(domain::ErrorCode::Io, "Cannot read " + file.string());
  return QString::fromUtf8(f.readAll());
}
domain::Result<void> writeText(const fs::path& file, const QString& text) {
  QSaveFile f(qstr(file.string())); // атомарная запись
  if (!f.open(QIODevice::WriteOnly))
    return domain::fail<void>(domain::ErrorCode::Io, "Cannot write " + file.string());
  f.write(text.toUtf8());
  if (!f.commit()) return domain::fail<void>(domain::ErrorCode::Io, "Commit failed " + file.string());
  return {};
}
} // namespace

domain::Result<std::vector<Track>> loadPlaylist(const fs::path& file) {
  auto fmt = formatForPath(file);
  if (!fmt) return std::unexpected(fmt.error());
  auto text = readText(file);
  if (!text) return std::unexpected(text.error());
  const fs::path base = file.parent_path();
  std::vector<Track> out;
  const auto addEntry = [&](const std::string& raw, double dur, const std::string& title) {
    if (raw.empty() || raw.find('\0') != std::string::npos) return;
    Track t;
    t.path = resolveEntry(base, raw);
    t.duration = dur;
    t.title = title;
    std::error_code ec;
    t.available = fs::is_regular_file(t.path, ec) && !ec;
    if (t.available) t.size = static_cast<std::int64_t>(fs::file_size(t.path, ec));
    out.push_back(std::move(t));
  };
  switch (*fmt) {
  case PlaylistFormat::Json: {
    QJsonParseError pe{};
    const auto doc = QJsonDocument::fromJson(text->toUtf8(), &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject())
      return domain::fail<std::vector<Track>>(domain::ErrorCode::Playlist, "Bad JSON: " + u8(pe.errorString()));
    const auto obj = doc.object();
    if (obj.value("version").toInt() != 1)
      return domain::fail<std::vector<Track>>(domain::ErrorCode::Playlist, "Unsupported playlist version");
    for (const auto& v : obj.value("entries").toArray()) {
      const auto e = v.toObject();
      addEntry(u8(e.value("path").toString()), e.value("duration").toDouble(),
               u8(e.value("title").toString()));
      if (!out.empty()) {
        out.back().artist = u8(e.value("artist").toString());
        out.back().album = u8(e.value("album").toString());
      }
    }
    break;
  }
  case PlaylistFormat::M3u: {
    double pendingDur = 0;
    std::string pendingTitle;
    const auto lines = text->split(QRegularExpression("[\r\n]+"));
    for (const auto& line : lines) {
      const std::string s = u8(line.trimmed());
      if (s.empty()) continue;
      if (s.starts_with("#EXTINF:")) {
        const auto comma = s.find(',');
        pendingDur = std::atof(s.c_str() + 8);
        pendingTitle = comma == std::string::npos ? "" : s.substr(comma + 1);
      } else if (!s.starts_with("#")) {
        addEntry(s, pendingDur, pendingTitle);
        pendingDur = 0; pendingTitle.clear();
      }
    }
    break;
  }
  case PlaylistFormat::Pls: {
    for (const auto& line : text->split(QRegularExpression("[\r\n]+"))) {
      const std::string s = u8(line.trimmed());
      if (s.rfind("File", 0) == 0) {
        const auto eq = s.find('=');
        if (eq != std::string::npos) addEntry(s.substr(eq + 1), 0, "");
      }
    }
    break;
  }
  }
  return out;
}

domain::Result<void> savePlaylist(const fs::path& file, const std::vector<Track>& tracks) {
  auto fmt = formatForPath(file);
  if (!fmt) return std::unexpected(fmt.error()); // Result<void> из ошибки
  QString text;
  switch (*fmt) {
  case PlaylistFormat::Json: {
    QJsonArray arr;
    for (const auto& t : tracks) {
      QJsonObject e;
      e["path"] = qstr(t.path.string());
      e["title"] = qstr(t.title);
      e["artist"] = qstr(t.artist);
      e["album"] = qstr(t.album);
      e["duration"] = t.duration;
      arr.append(e);
    }
    QJsonObject root;
    root["version"] = 1;
    root["entries"] = arr;
    text = QString::fromUtf8(QJsonDocument(root).toJson());
    break;
  }
  case PlaylistFormat::M3u: {
    text = "#EXTM3U\n";
    for (const auto& t : tracks)
      text += QString("#EXTINF:%1,%2\n%3\n").arg(static_cast<int>(t.duration)).arg(qstr(t.displayName()))
              .arg(qstr(t.path.string()));
    break;
  }
  case PlaylistFormat::Pls: {
    text = "[playlist]\n";
    int i = 1;
    for (const auto& t : tracks) {
      text += QString("File%1=%2\nTitle%1=%3\nLength%1=%4\n")
                .arg(i).arg(qstr(t.path.string())).arg(qstr(t.displayName())).arg(static_cast<int>(t.duration));
      ++i;
    }
    text += QString("NumberOfEntries=%1\nVersion=2\n").arg(tracks.size());
    break;
  }
  }
  return writeText(file, text);
}
} // namespace mp::playlist
