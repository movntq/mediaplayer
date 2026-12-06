module;
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
/// @file mediaplayer.metadata — TagLib (официальный API): теги, обложки (PICTURE),
/// versioned JSON backup/restore, CSV с dry-run и защитой от CSV-injection.
export module mediaplayer.metadata;
import mediaplayer.domain;

export namespace mp::metadata {

inline constexpr std::size_t kMaxArtworkBytes = 16u << 20; ///< Лимит обложки: 16 МБ.
inline constexpr int kMaxArtworkDim = 8192;

domain::Result<domain::TagData> readTags(const std::filesystem::path& file);
domain::Result<void> writeTags(const std::filesystem::path& file, const domain::TagData& tags);
domain::Result<double> readDuration(const std::filesystem::path& file);
domain::Result<std::vector<domain::Picture>> readPictures(const std::filesystem::path& file);
/// Заменяет Front Cover (остальные картинки сохраняет).
domain::Result<void> embedPicture(const std::filesystem::path& file, const domain::Picture& pic);

struct BackupReport { int changed = 0, skipped = 0; std::vector<std::string> errors; };
/// Versioned JSON: {"schema":"mediaplayer.tagbackup","version":1,...}. dryRun ничего не пишет.
domain::Result<std::string> backupTags(const std::vector<std::filesystem::path>& files);
domain::Result<BackupReport> restoreTags(const std::string& json, bool dryRun);

struct CsvTable { std::vector<std::string> headers; std::vector<std::vector<std::string>> rows; };
/// Экранирование + защита от injection: ячейки, начинающиеся с = + - @ \t \r, получают префикс '.
std::string csvEscapeCell(std::string_view cell);
domain::Result<std::string> csvExport(const std::vector<domain::Track>& tracks);
domain::Result<CsvTable> csvParse(const std::string& text);
struct TagChange { std::string path, field, oldValue, newValue; };
struct CsvReport { std::vector<TagChange> changes; int skipped = 0; std::vector<std::string> errors; };
/// dryRun=true — только предпросмотр изменений; иначе применяет writeTags.
domain::Result<CsvReport> csvApply(const CsvTable& table, bool dryRun);
} // namespace mp::metadata
