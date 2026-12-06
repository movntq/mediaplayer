module;
#include <cstdint>
#include <filesystem>
#include <list>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>
/// @file mediaplayer.artwork — LRU-кэш обложек. Интерфейс Qt-free:
/// изображения отдаются как tightly-packed RGBA8888; конвертация в QImage — на GUI-границе.
export module mediaplayer.artwork;
import mediaplayer.domain;

export namespace mp::artwork {

	struct Image {
		int width = 0, height = 0;
		std::vector<std::uint8_t> rgba; ///< w*h*4, RGBA8888
	};

	class ArtworkCache {
	public:
		explicit ArtworkCache(std::int64_t budgetBytes = 64 << 20) : budget_(budgetBytes) {}
		std::optional<Image> get(const std::filesystem::path& file);
		void setBudget(std::int64_t bytes);
		std::int64_t budget() const { return budget_; }
		std::int64_t usedBytes() const { return used_; }
		void clear();
	private:
		struct Entry { std::string key; Image img; std::int64_t bytes; };
		void evict();
		std::int64_t budget_, used_ = 0;
		std::list<Entry> lru_;
		std::unordered_map<std::string, std::list<Entry>::iterator> index_;
	};

	domain::Result<Image> loadArtworkFile(const std::filesystem::path& file);
	std::vector<std::filesystem::path> findArtworkCandidates(const std::filesystem::path& dir);
} // namespace mp::artwork