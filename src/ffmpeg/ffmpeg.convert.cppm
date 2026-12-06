module;
#include "av_headers.h"
#include <cstddef>
#include <vector>
export module mediaplayer.ffmpeg:convert;
import mediaplayer.domain;
import mediaplayer.audio;
import mediaplayer.video;
import :raii;

export namespace mp::ffmpeg {

/// libswresample -> S16 interleaved. Скорость: вход трактуется как rate*speed (тон меняется, как у винила).
class SwrConverter {
public:
  domain::Result<void> init(const AVFrame& in, int outRate, int outChannels, double speed);
  /// Возвращает число выходных сэмплов на канал; out — interleaved S16 байты.
  domain::Result<int> convert(const AVFrame& in, std::vector<std::byte>& out);
private:
  SwrPtr swr_;
  int outRate_ = 0, outCh_ = 0;
  int inRate_ = 0;
  AVSampleFormat inFmt_ = AV_SAMPLE_FMT_NONE;
  double speed_ = 1.0;
  int inLayoutKey_ = 0;
};

/// libswscale -> RGBA, с учётом цветового пространства кадра.
class SwsConverter {
public:
  domain::Result<void> init(int w, int h, AVPixelFormat fmt, int colorspace, int range);
  domain::Result<void> convert(const AVFrame& in, video::VideoFrame& out);
private:
  SwsPtr sws_;
  int w_ = 0, h_ = 0;
  AVPixelFormat fmt_ = AV_PIX_FMT_NONE;
};
} // namespace mp::ffmpeg
