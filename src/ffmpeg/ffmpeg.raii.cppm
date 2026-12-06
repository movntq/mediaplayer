module;
#include "av_headers.h"
#include <expected>
#include <filesystem>
#include <memory>
#include <stop_token>
#include <string>
export module mediaplayer.ffmpeg:raii;
import mediaplayer.domain;
import :error;

export namespace mp::ffmpeg {

struct FormatDeleter { void operator()(AVFormatContext* p) const { if (p) avformat_close_input(&p); } };
struct CodecDeleter { void operator()(AVCodecContext* p) const { if (p) avcodec_free_context(&p); } };
struct PacketDeleter { void operator()(AVPacket* p) const { if (p) av_packet_free(&p); } };
struct FrameDeleter { void operator()(AVFrame* p) const { if (p) av_frame_free(&p); } };
struct SwsDeleter { void operator()(SwsContext* p) const { if (p) sws_freeContext(p); } };
struct SwrDeleter { void operator()(SwrContext* p) const { if (p) swr_free(&p); } };
struct ParamsDeleter { void operator()(AVCodecParameters* p) const { if (p) avcodec_parameters_free(&p); } };
struct BufferRefDeleter { void operator()(AVBufferRef* p) const { if (p) av_buffer_unref(&p); } };

using FormatPtr = std::unique_ptr<AVFormatContext, FormatDeleter>;
using CodecPtr = std::unique_ptr<AVCodecContext, CodecDeleter>;
using PacketPtr = std::unique_ptr<AVPacket, PacketDeleter>;
using FramePtr = std::unique_ptr<AVFrame, FrameDeleter>;
using SwsPtr = std::unique_ptr<SwsContext, SwsDeleter>;
using SwrPtr = std::unique_ptr<SwrContext, SwrDeleter>;
using ParamsPtr = std::unique_ptr<AVCodecParameters, ParamsDeleter>;
using BufferRefPtr = std::unique_ptr<AVBufferRef, BufferRefDeleter>;

inline PacketPtr makePacket() { return PacketPtr(av_packet_alloc()); }
inline FramePtr makeFrame() { return FramePtr(av_frame_alloc()); }

/// interrupt_callback: прерывает av_read_frame/avformat_open_input при stop_token.
struct InterruptState { std::stop_token token; };
inline int interruptCb(void* opaque) {
  auto const* s = static_cast<InterruptState*>(opaque);
  return s != nullptr && s->token.stop_requested() ? 1 : 0;
}

/// Владеет форматом и interrupt-состоянием (порядок уничтожения безопасен).
struct AvInput {
  std::unique_ptr<InterruptState> interrupt;
  FormatPtr fmt;
  [[nodiscard]] AVFormatContext* raw() const { return fmt.get(); }
};

/// Открывает вход с лимитами probe (защита от повреждённых/гигантских файлов).
inline domain::Result<std::unique_ptr<AvInput>> openAvInput(const std::filesystem::path& path,
                                                            std::stop_token token) {
  auto in = std::make_unique<AvInput>();
  in->interrupt = std::make_unique<InterruptState>(InterruptState{token});
  AVFormatContext* raw = avformat_alloc_context();
  if (!raw) return domain::fail<std::unique_ptr<AvInput>>(domain::ErrorCode::Codec, "avformat_alloc_context");
  raw->interrupt_callback = {&interruptCb, in->interrupt.get()};
  raw->probesize = 5 * 1024 * 1024;
  raw->max_analyze_duration = 3 * AV_TIME_BASE;
  AVDictionary* opts = nullptr;
  av_dict_set(&opts, "probesize", "5000000", 0);
  const std::string utf8 = path.string();
  const int ret = avformat_open_input(&raw, utf8.c_str(), nullptr, &opts);
  av_dict_free(&opts);
  if (ret < 0) return std::unexpected(avError(ret));
  in->fmt.reset(raw);
  return in;
}

/// Копия параметров потока: декадеры владеют своими контекстами, формат — demux-поток.
struct StreamInfo {
  int index = -1;
  AVRational timeBase{1, 1};
  ParamsPtr params;
};
inline StreamInfo copyStreamInfo(const AVStream* st) {
  StreamInfo si;
  si.index = st->index;
  si.timeBase = st->time_base;
  si.params.reset(avcodec_parameters_alloc());
  avcodec_parameters_copy(si.params.get(), st->codecpar);
  return si;
}
} // namespace mp::ffmpeg
