module;
#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>
module mediaplayer.metadata;
import mediaplayer.domain;

namespace mp::metadata {
namespace fs = std::filesystem;

std::string csvEscapeCell(std::string_view cell) {
  std::string s(cell);
  if (!s.empty() && (s[0] == '=' || s[0] == '+' || s[0] == '-' || s[0] == '@' ||
                     s[0] == '\t' || s[0] == '\r'))
    s.insert(s.begin(), '\''); // CSV injection guard
  if (s.find_first_of(",\"\n\r") == std::string::npos) return s;
  std::string r = "\"";
  for (char c : s) { if (c == '"') r += '"'; r += c; }
  r += '"';
  return r;
}

domain::Result<std::string> csvExport(const std::vector<domain::Track>& tracks) {
  std::string out = "path,title,artist,album,genre,year,track,comment\n";
  for (const auto& t : tracks) {
    const std::array cells{t.path.string(), t.title, t.artist, t.album, t.genre,
                           t.year ? std::to_string(t.year) : std::string(),
                           t.trackNo ? std::to_string(t.trackNo) : std::string(), std::string()};
    bool first = true;
    for (const auto& c : cells) {
      if (!first) out += ',';
      out += csvEscapeCell(c);
      first = false;
    }
    out += '\n';
  }
  return out;
}

domain::Result<CsvTable> csvParse(const std::string& text) {
  CsvTable table;
  std::vector<std::string> row;
  std::string field;
  bool inQuotes = false;
  constexpr std::size_t kMaxField = 1u << 20, kMaxRows = 100000;
  const auto endField = [&] {
    row.push_back(std::move(field));
    field.clear();
  };
  const auto endRow = [&] {
    endField();
    if (!(row.size() == 1 && row[0].empty())) table.rows.push_back(std::move(row));
    row.clear();
  };
  for (std::size_t i = 0; i < text.size(); ++i) {
    const char c = text[i];
    if (field.size() > kMaxField || table.rows.size() > kMaxRows)
      return domain::fail<CsvTable>(domain::ErrorCode::Csv, "CSV limits exceeded");
    if (inQuotes) {
      if (c == '"') {
        if (i + 1 < text.size() && text[i + 1] == '"') { field += '"'; ++i; }
        else inQuotes = false;
      } else field += c;
    } else if (c == '"' && field.empty()) inQuotes = true;
    else if (c == ',') endField();
    else if (c == '\n') endRow();
    else if (c != '\r') field += c;
  }
  if (inQuotes) return domain::fail<CsvTable>(domain::ErrorCode::Csv, "Unterminated quoted field");
  if (!field.empty() || !row.empty()) endRow();
  if (table.rows.empty()) return domain::fail<CsvTable>(domain::ErrorCode::Csv, "Empty CSV");
  table.headers = std::move(table.rows.front());
  table.rows.erase(table.rows.begin());
  return table;
}

domain::Result<CsvReport> csvApply(const CsvTable& table, bool dryRun) {
  const auto col = [&](const char* name) -> int {
    const auto it = std::find(table.headers.begin(), table.headers.end(), name);
    return it == table.headers.end() ? -1 : static_cast<int>(it - table.headers.begin());
  };
  const int pathCol = col("path");
  if (pathCol < 0) return domain::fail<CsvReport>(domain::ErrorCode::Csv, "CSV must contain 'path' column");
  CsvReport report;
  for (const auto& row : table.rows) {
    if (static_cast<std::size_t>(pathCol) >= row.size()) { ++report.skipped; continue; }
    std::error_code ec;
    const fs::path p = fs::weakly_canonical(fs::path(row[static_cast<std::size_t>(pathCol)]), ec);
    if (ec || !fs::is_regular_file(p, ec) || fs::is_symlink(p, ec)) { ++report.skipped; continue; }
    auto current = readTags(p);
    if (!current) { report.errors.push_back(current.error().message); continue; }
    domain::TagData next = *current;
    const auto get = [&](const char* name) -> std::string {
      const int c = col(name);
      if (c < 0 || static_cast<std::size_t>(c) >= row.size()) return {};
      std::string v = row[static_cast<std::size_t>(c)];
      if (!v.empty() && v[0] == '\'') v.erase(v.begin()); // снять наш injection-префикс
      return v;
    };
    const auto upd = [&](const char* name, std::string& dst) {
      const int c = col(name);
      if (c < 0) return;
      const std::string v = get(name);
      if (v != dst) {
        report.changes.push_back({p.string(), name, dst, v});
        dst = v;
      }
    };
    upd("title", next.title); upd("artist", next.artist); upd("album", next.album);
    upd("genre", next.genre); upd("comment", next.comment);
    if (col("year") >= 0) {
      const int y = std::atoi(get("year").c_str());
      if (y != next.year) { report.changes.push_back({p.string(), "year", std::to_string(next.year), std::to_string(y)}); next.year = y; }
    }
    if (col("track") >= 0) {
      const int n = std::atoi(get("track").c_str());
      if (n != next.trackNo) { report.changes.push_back({p.string(), "track", std::to_string(next.trackNo), std::to_string(n)}); next.trackNo = n; }
    }
    if (!dryRun && !report.changes.empty()) {
      if (auto r = writeTags(p, next); !r) report.errors.push_back(r.error().message);
    }
  }
  return report;
}
} // namespace mp::metadata
