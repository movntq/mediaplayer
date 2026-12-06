module;
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <utility>
/// @file mediaplayer.application — порты (dependency inversion) и политика воспроизведения.
/// Инфраструктура (ffmpeg/Qt) реализует порты; GUI — композиционный корень.
export module mediaplayer.application;
import mediaplayer.domain;
import mediaplayer.audio;
import mediaplayer.video;
import mediaplayer.playlist;

export namespace mp::application {
	using domain::PlaybackState;
	struct AudioFormat {
		int sampleRate = 48000;
		int channels = 2;
	}; ///< Выход всегда S16 interleaved.

	/// Порт аудиовыхода. Реализация — QtAudioSink (Qt Multimedia, GUI-граница).
	/// Контракт потоков: write/writable/processedUSecs/pendingBytes/flush — любой поток;
	/// open/close/pause/resume/setVolume — только GUI-поток.
	class IAudioSink {
	  public:
		IAudioSink() = default;
		virtual ~IAudioSink() = default;
		IAudioSink(const IAudioSink&) = delete;
		IAudioSink& operator=(const IAudioSink&) = delete;
		IAudioSink(IAudioSink&&) = delete;
		IAudioSink& operator=(IAudioSink&&) = delete;
		virtual domain::Result<AudioFormat> open(const AudioFormat& requested) = 0;
		virtual void write(std::span<const std::byte> pcm) = 0;
		[[nodiscard]] virtual std::size_t writable() const = 0;
		[[nodiscard]] virtual std::int64_t processedUSecs()
			const = 0; ///< Относительно последнего flush().
		[[nodiscard]] virtual std::size_t pendingBytes() const = 0;
		virtual void flush() = 0;
		virtual void pause() = 0;
		virtual void resume() = 0;
		virtual void close() = 0;
		virtual void setVolume(double linear) = 0;
	};

	/// Порт видеовывода. Реализация — VideoWidget (QOpenGLWidget). present() — любой поток.
	class IVideoSink {
	  public:
		IVideoSink() = default;
		virtual ~IVideoSink() = default;
		IVideoSink(const IVideoSink&) = delete;
		IVideoSink& operator=(const IVideoSink&) = delete;
		IVideoSink(IVideoSink&&) = delete;
		IVideoSink& operator=(IVideoSink&&) = delete;
		virtual void present(video::VideoFramePtr frame) = 0;
		virtual void clear() = 0;
	};

	struct BackendEvents {
		std::function<void(const domain::Error&)> onError;
	};

	/// Порт медиабэкенда. Реализация — ffmpeg::FFmpegBackend (5 worker-потоков).
	/// Все методы, кроме position/duration/eofReached/hasVideo, вызываются из GUI-потока.
	class IMediaBackend {
	  public:
		IMediaBackend() = default;
		virtual ~IMediaBackend() = default;
		IMediaBackend(const IMediaBackend&) = delete;
		IMediaBackend& operator=(const IMediaBackend&) = delete;
		IMediaBackend(IMediaBackend&&) = delete;
		IMediaBackend& operator=(IMediaBackend&&) = delete;
		virtual domain::Result<domain::MediaInfo> open(const std::filesystem::path&,
		                                               bool hwDecode) = 0;
		virtual void start() = 0;
		virtual void pause() = 0;
		virtual void resume() = 0;
		virtual void stop() = 0;
		virtual void seek(double seconds) = 0;
		virtual void setSpeed(double speed) = 0;
		[[nodiscard]] virtual double position() const = 0;
		[[nodiscard]] virtual double duration() const = 0;
		[[nodiscard]] virtual bool hasVideo() const = 0;
		[[nodiscard]] virtual bool eofReached() const = 0;
	};

	struct ControllerEvents {
		std::function<void(int oldIndex, double oldPos, int newIndex)> onTrackChanged;
		std::function<void(PlaybackState)> onState;
		std::function<void(const domain::Error&)> onError;
	};

	/// Политика: очередь треков, repeat Off/All/One, A–B, состояние. Не владеет бэкендом/синком.
	class PlaybackController {
	  public:
		PlaybackController(IMediaBackend& backend, IAudioSink& audio,
		                   playlist::PlaylistStore& store, ControllerEvents events);
		domain::Result<void> openIndex(int index, std::optional<double> resumePos, bool hwDecode);
		void playPause();
		void stop();
		void next();
		void previous();
		void seekTo(double seconds);
		void seekBy(double delta);
		void setSpeed(double speed);
		void setVolume(double volume);
		void setMuted(bool muted);
		void setRepeat(domain::RepeatMode repeatMode) { m_repeat = repeatMode; }
		[[nodiscard]] domain::RepeatMode repeat() const { return m_repeat; }
		void setAB(double aSeconds, double bSeconds);
		void clearAB() { m_ab.reset(); }
		[[nodiscard]] std::optional<std::pair<double, double>> ab() const { return m_ab; }
		/// Вызывается GUI-таймером ~10 Гц: A–B, авто-переход по EOS. Возвращает позицию (сек).
		double tick();
		[[nodiscard]] PlaybackState state() const { return m_state; }
		[[nodiscard]] int currentIndex() const { return m_current; }
		[[nodiscard]] double position() const { return m_backend.position(); }
		[[nodiscard]] double duration() const { return m_backend.duration(); }

	  private:
		void setState(PlaybackState state);
		domain::Result<void> advance(int dir, bool automatic);
		IMediaBackend& m_backend;
		IAudioSink& m_audio;
		playlist::PlaylistStore& m_store;
		ControllerEvents m_events;
		PlaybackState m_state = PlaybackState::Stopped;
		domain::RepeatMode m_repeat = domain::RepeatMode::Off;
		int m_current = -1;
		double m_volume = 1.0;
		bool m_muted = false, m_hw = false;
		std::optional<std::pair<double, double>> m_ab;
	};
} // namespace mp::application
