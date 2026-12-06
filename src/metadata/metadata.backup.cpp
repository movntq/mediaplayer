module;
#include <QByteArray>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QDateTime>
#include <expected>
#include <cstddef>
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>
#include <vector>
module mediaplayer.metadata;
import mediaplayer.domain;

namespace mp::metadata {
namespace fs = std::filesystem;

domain::Result<std::string> backupTags(const std::vector<fs::path>& files) {
  QJsonArray entries;
  for (const auto& f : files) {
    auto tags = readTags(f);
    if (!tags) continue;
    QJsonObject e;
    e["path"] = QString::fromUtf8(f.string());
    QJsonObject t;
    t["title"] = QString::fromUtf8(tags->title);
    t["artist"] = QString::fromUtf8(tags->artist);
    t["album"] = QString::fromUtf8(tags->album);
    t["genre"] = QString::fromUtf8(tags->genre);
    t["comment"] = QString::fromUtf8(tags->comment);
    t["year"] = tags->year;
    t["track"] = tags->trackNo;
    e["tags"] = t;
    QJsonArray pics;
    if (auto p = readPictures(f)) {
      for (const auto& pic : *p) {
        QJsonObject pj;
        pj["mime"] = QString::fromUtf8(pic.mime);
        pj["type"] = QString::fromUtf8(pic.pictureType);
        pj["description"] = QString::fromUtf8(pic.description);
        pj["dataBase64"] = QString::fromLatin1(QByteArray(
            reinterpret_cast<const char*>(pic.data.data()), static_cast<qsizetype>(pic.data.size())).toBase64());
        pics.append(pj);
      }
    }
    e["pictures"] = pics;
    entries.append(e);
  }
  QJsonObject root;
  root["schema"] = "mediaplayer.tagbackup";
  root["version"] = 1;
  root["created"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
  root["entries"] = entries;
  return QString::fromUtf8(QJsonDocument(root).toJson()).toStdString();
}

domain::Result<BackupReport> restoreTags(const std::string& json, bool dryRun) {
  QJsonParseError pe{};
  const auto doc = QJsonDocument::fromJson(QByteArray::fromStdString(json), &pe);
  if (pe.error != QJsonParseError::NoError || !doc.isObject())
    return domain::fail<BackupReport>(domain::ErrorCode::Format, "Bad backup JSON");
  const auto root = doc.object();
  if (root.value("schema").toString() != "mediaplayer.tagbackup" ||
      root.value("version").toInt() != 1)
    return domain::fail<BackupReport>(domain::ErrorCode::Unsupported, "Unknown backup schema/version");
  BackupReport report;
  for (const auto& v : root.value("entries").toArray()) {
    const auto e = v.toObject();
    const fs::path p(e.value("path").toString().toUtf8().toStdString());
    std::error_code ec;
    if (!fs::is_regular_file(p, ec) || fs::is_symlink(p, ec)) { ++report.skipped; continue; }
    const auto t = e.value("tags").toObject();
    domain::TagData tags;
    tags.title = t.value("title").toString().toUtf8().toStdString();
    tags.artist = t.value("artist").toString().toUtf8().toStdString();
    tags.album = t.value("album").toString().toUtf8().toStdString();
    tags.genre = t.value("genre").toString().toUtf8().toStdString();
    tags.comment = t.value("comment").toString().toUtf8().toStdString();
    tags.year = t.value("year").toInt();
    tags.trackNo = t.value("track").toInt();
    ++report.changed;
    if (dryRun) continue;
    if (auto r = writeTags(p, tags); !r) { report.errors.push_back(r.error().message); continue; }
    for (const auto& pv : e.value("pictures").toArray()) {
      const auto pj = pv.toObject();
      domain::Picture pic;
      pic.mime = pj.value("mime").toString().toUtf8().toStdString();
      pic.pictureType = pj.value("type").toString().toUtf8().toStdString();
      pic.description = pj.value("description").toString().toUtf8().toStdString();
      const auto bytes = QByteArray::fromBase64(pj.value("dataBase64").toString().toLatin1());
      if (std::cmp_greater(bytes.size(), kMaxArtworkBytes)) { report.errors.emplace_back("oversized artwork skipped"); continue; }
      pic.data.assign(bytes.begin(), bytes.end());
      if (pic.pictureType == "Front Cover")
        if (auto r = embedPicture(p, pic); !r) report.errors.push_back(r.error().message);
    }
  }
  return report;
}
} // namespace mp::metadata
