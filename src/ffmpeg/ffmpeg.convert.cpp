module;
#include "av_headers.h"
#include <expected>
#include <cstddef>
#include <cstdint>
#include <vector>
module mediaplayer.ffmpeg;
import mediaplayer.domain;
import mediaplayer.video;

namespace mp::ffmpeg {

domain::Result<void> SwrConverter::init(const AVFrame& in, int outRate, int outChannels, double speed) {
  const int effRate = static_cast<int>(static_cast<double>(in.sample_rate) * speed);
  const int layoutKey = in.ch_layout.u.mask ? static_cast<int>(in.ch_layout.u.mask) : in.ch_layout.nb_channels;
  if (swr_ && inRate_ == effRate && inFmt_ == in.format && outRate_ == outRate &&
      outCh_ == outChannels && inLayoutKey_ == layoutKey && speed_ == speed)
    return {};
  AVChannelLayout outLayout;
  av_channel_layout_default(&outLayout, outChannels);
  SwrContext* raw = nullptr;
  const int ret = swr_alloc_set_opts2(&raw, &outLayout, AV_SAMPLE_FMT_S16, outRate,
                                      &in.ch_layout, static_cast<AVSampleFormat>(in.format), effRate, 0, nullptr);
  if (ret < 0 || !raw) return domain::fail<void>(domain::ErrorCode::Codec, "swr_alloc_set_opts2");
  swr_.reset(raw);
  if (swr_init(swr_.get()) < 0) { swr_.reset(); return domain::fail<void>(domain::ErrorCode::Codec, "swr_init"); }
  inRate_ = effRate; inFmt_ = static_cast<AVSampleFormat>(in.format); outRate_ = outRate; outCh_ = outChannels;
  speed_ = speed; inLayoutKey_ = layoutKey;
  return {};
}

domain::Result<int> SwrConverter::convert(const AVFrame& in, std::vector<std::byte>& out) {
  if (!swr_) return domain::fail<int>(domain::ErrorCode::Invalid, "swr not initialized");
  const int maxOut = static_cast<int>(av_rescale_rnd(swr_get_delay(swr_.get(), inRate_) + in.nb_samples,
                                        outRate_, inRate_, AV_ROUND_UP));
  out.resize(static_cast<std::size_t>(maxOut) * static_cast<std::size_t>(outCh_) * 2);
  auto* outPtr = reinterpret_cast<std::uint8_t*>(out.data());
  const int n = swr_convert(swr_.get(), &outPtr, maxOut,
                            const_cast<const std::uint8_t**>(in.extended_data), in.nb_samples);
  if (n < 0) return std::unexpected(avError(n));
  out.resize(static_cast<std::size_t>(n) * static_cast<std::size_t>(outCh_) * 2);
  return n;
}

domain::Result<void> SwsConverter::init(int w, int h, AVPixelFormat fmt, int colorspace, int range) {
  if (sws_ && w_ == w && h_ == h && fmt_ == fmt) return {};
  SwsContext* raw = sws_getContext(w, h, fmt, w, h, AV_PIX_FMT_RGBA, SWS_BILINEAR, nullptr, nullptr, nullptr);
  if (!raw) return domain::fail<void>(domain::ErrorCode::Codec, "sws_getContext");
  sws_.reset(raw);
  const int* coef = sws_getCoefficients(colorspace == AVCOL_SPC_BT709 ? SWS_CS_ITU709 : SWS_CS_DEFAULT);
  const int srcRange = range == AVCOL_RANGE_JPEG ? 1 : 0;
  sws_setColorspaceDetails(sws_.get(), coef, srcRange, sws_getCoefficients(SWS_CS_DEFAULT), 1, 0, 1 << 16, 1 << 16);
  w_ = w; h_ = h; fmt_ = fmt;
  return {};
}

domain::Result<void> SwsConverter::convert(const AVFrame& in, video::VideoFrame& out) {
  if (!sws_) return domain::fail<void>(domain::ErrorCode::Invalid, "sws not initialized");
  out.width = in.width; out.height = in.height;
  out.rgba.resize(static_cast<std::size_t>(in.width) * static_cast<std::size_t>(in.height) * 4);
  std::uint8_t* dst[4] = {out.rgba.data(), nullptr, nullptr, nullptr};
  int dstStride[4] = {in.width * 4, 0, 0, 0};
  const int n = sws_scale(sws_.get(), in.data, in.linesize, 0, in.height, dst, dstStride);
  if (n != in.height) return domain::fail<void>(domain::ErrorCode::Codec, "sws_scale incomplete");
  return {};
}
} // namespace mp::ffmpeg
