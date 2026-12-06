module;
#include <taglib/fileref.h>
#include <taglib/tag.h>
#include <taglib/tpropertymap.h>
#include <taglib/tvariant.h>
#include <taglib/tbytevector.h>
#include <taglib/audioproperties.h>
#include <algorithm>
#include <taglib/tstringlist.h>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>
module mediaplayer.metadata;
import mediaplayer.domain;

namespace mp::metadata {
namespace fs = std::filesystem;
using domain::TagData;
using domain::Picture;

namespace {
// TagLib 2.x: FileName принимает const char* (UTF-8) или const wchar_t* (Windows) —
// fs::path::c_str() даёт нужный тип на каждой платформе.
TagLib::FileRef openRef(const fs::path& p) { return TagLib::FileRef(static_cast<TagLib::FileName>(p.c_str())); }
std::string u8(const TagLib::String& s) { return s.to8Bit(true); }
TagLib::String tl(const std::string& s) { return {s, TagLib::String::UTF8}; }
std::string first(const TagLib::PropertyMap& m, const char* key) {
  const auto it = m.find(key);
  return it == m.end() || it->second.isEmpty() ? std::string() : u8(it->second.front());
}
} // namespace

domain::Result<TagData> readTags(const fs::path& file) {
  const auto ref = openRef(file);
  if (ref.isNull()) return domain::fail<TagData>(domain::ErrorCode::Format, "TagLib cannot open " + file.string());
  const auto props = ref.properties();
  TagData t;
  t.title = first(props, "TITLE");
  t.artist = first(props, "ARTIST");
  t.album = first(props, "ALBUM");
  t.genre = first(props, "GENRE");
  t.comment = first(props, "COMMENT");
  t.year = std::atoi(first(props, "DATE").c_str());
  t.trackNo = std::atoi(first(props, "TRACKNUMBER").c_str());
  return t;
}

domain::Result<void> writeTags(const fs::path& file, const TagData& t) {
  auto ref = openRef(file);
  if (ref.isNull()) return domain::fail<void>(domain::ErrorCode::Format, "TagLib cannot open " + file.string());
  TagLib::PropertyMap props = ref.properties();
  const auto set = [&](const char* key, const std::string& v) {
    if (v.empty()) props.erase(key);
    else props.replace(key, TagLib::StringList(tl(v)));
  };
  set("TITLE", t.title); set("ARTIST", t.artist); set("ALBUM", t.album);
  set("GENRE", t.genre); set("COMMENT", t.comment);
  set("DATE", t.year > 0 ? std::to_string(t.year) : "");
  set("TRACKNUMBER", t.trackNo > 0 ? std::to_string(t.trackNo) : "");
  const auto rejected = ref.setProperties(props);
  if (!rejected.isEmpty())
    return domain::fail<void>(domain::ErrorCode::Unsupported, "Unsupported tag fields for " + file.string());
  if (!ref.save()) return domain::fail<void>(domain::ErrorCode::Io, "Tag save failed: " + file.string());
  return {};
}

domain::Result<double> readDuration(const fs::path& file) {
  const auto ref = openRef(file);
  if (ref.isNull() || (ref.audioProperties() == nullptr))
    return domain::fail<double>(domain::ErrorCode::Format, "No audio properties: " + file.string());
  return static_cast<double>(ref.audioProperties()->lengthInMilliseconds()) / 1000.0;
}

domain::Result<std::vector<Picture>> readPictures(const fs::path& file) {
  auto ref = openRef(file);
  if (ref.isNull()) return domain::fail<std::vector<Picture>>(domain::ErrorCode::Format, file.string());
  std::vector<Picture> out;
  for (const auto& map : ref.complexProperties("PICTURE")) {
    Picture p;
    const auto data = map.value("data").toByteVector();
    if (static_cast<std::size_t>(data.size()) > kMaxArtworkBytes) continue; // oversized artwork guard
    p.data.assign(data.begin(), data.end());
    p.mime = u8(map.value("mimeType").toString());
    p.description = u8(map.value("description").toString());
    p.pictureType = u8(map.value("pictureType").toString());
    if (p.mime.empty()) p.mime = "image/jpeg";
    out.push_back(std::move(p));
  }
  return out;
}

domain::Result<void> embedPicture(const fs::path& file, const Picture& pic) {
  if (pic.data.size() > kMaxArtworkBytes)
    return domain::fail<void>(domain::ErrorCode::Artwork, "Artwork exceeds 16 MiB limit");
  auto ref = openRef(file);
  if (ref.isNull()) return domain::fail<void>(domain::ErrorCode::Format, file.string());
  auto pics = ref.complexProperties("PICTURE");
  TagLib::List<TagLib::VariantMap> kept;
  for (const auto& m : pics)
    if (u8(m.value("pictureType").toString()) != "Front Cover") kept.append(m);
  TagLib::VariantMap front;
  front.insert("data", TagLib::ByteVector(reinterpret_cast<const char*>(pic.data.data()),
                                          static_cast<unsigned>(pic.data.size())));
  front.insert("mimeType", tl(pic.mime));
  front.insert("description", tl(pic.description));
  front.insert("pictureType", tl("Front Cover"));
  kept.append(front);
  if (!ref.setComplexProperties("PICTURE", kept))
    return domain::fail<void>(domain::ErrorCode::Unsupported, "PICTURE not supported for " + file.string());
  if (!ref.save()) return domain::fail<void>(domain::ErrorCode::Io, "Tag save failed");
  return {};
}
} // namespace mp::metadata
