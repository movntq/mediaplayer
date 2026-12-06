module;
#include "av_headers.h"
#include <atomic>
#include <filesystem>
#include <memory>
#include <stop_token>
#include <thread>
/// @file FFmpegBackend: demux / audio-decode / video-decode / audio-render / video-render.
/// Владение: каждый поток владеет своими ресурсами; очереди — единственная точка обмена.
export module mediaplayer.ffmpeg:backend;
import mediaplayer.domain;
import mediaplayer.application;
import mediaplayer.audio;
import mediaplayer.video;
import :raii;
import :queue;
import :error;

export namespace mp::ffmpeg {

class FFmpegBackend final : public application::IMediaBackend {
public:
  FFmpegBackend(application::IAudioSink& audioSink, application::IVideoSink& videoSink,
                audio::VisualizationTap& tap, application::BackendEvents events);
  ~FFmpegBackend() override;

  domain::Result<domain::MediaInfo> open(const std::filesystem::path& path, bool hwDecode) override;
  void start() override;
  void pause() override;
  void resume() override;
  void stop() override;
  void seek(double seconds) override;
  void setSpeed(double s) override;
  double position() const override;
  double duration() const override { return info_.duration; }
  bool hasVideo() const override { return info_.hasVideo; }
  bool eofReached() const override;

private:
  void demuxLoop(std::stop_token st);
  void decodeLoop(std::stop_token st, bool video);
  void audioRenderLoop(std::stop_token st);
  void videoRenderLoop(std::stop_token st);
  double masterPosition() const;

  application::IAudioSink& audioSink_;
  application::IVideoSink& videoSink_;
  audio::VisualizationTap& tap_;
  application::BackendEvents events_;

  std::filesystem::path path_;
  domain::MediaInfo info_{};
  StreamInfo audioStream_, videoStream_;
  application::AudioFormat outFmt_{48000, 2};
  bool hwRequested_ = false;

  std::stop_source stopSrc_;
  std::jthread demux_, audioDec_, videoDec_, audioRen_, videoRen_;

  BoundedQueue<PacketPtr> audioPkts_{512, 4U << 20};
  BoundedQueue<PacketPtr> videoPkts_{256, 32U << 20};
  BoundedQueue<FramePtr> audioFrames_{96, 4U << 20};
  BoundedQueue<FramePtr> videoFrames_{6, 96U << 20};

  std::atomic<int> serial_{0};
  std::atomic<double> seekReq_{-1.0};
  std::atomic<double> speed_{1.0};
  std::atomic<bool> paused_{false}, audioDone_{false}, videoDone_{false}, opened_{false};
  audio::AudioClock audioClock_{};
  audio::WallClock wallClock_{};
};
} // namespace mp::ffmpeg
