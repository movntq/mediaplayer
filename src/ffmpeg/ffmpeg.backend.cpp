module;
#include "av_headers.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <expected>
#include <filesystem>
#include <memory>
#include <span>
#include <stop_token>
#include <string>
#include <thread>
#include <utility>
module mediaplayer.ffmpeg;
import mediaplayer.domain;
import mediaplayer.application;
import mediaplayer.video;
import mediaplayer.audio;

namespace mp::ffmpeg {
using namespace std::chrono_literals;
namespace dom = domain;

// ---- Лицензионный контроль и av_log-мост ----
dom::Result<void> checkLicenseConfiguration() {
  const char* cfg = avutil_configuration();
  const bool gpl = std::strstr(cfg, "--enable-gpl") != nullptr;
  const bool nonfree = std::strstr(cfg, "--enable-nonfree") != nullptr;
#if !MEDIAPLAYER_ENABLE_GPL_CODECS
  if (gpl) return dom::fail<void>(dom::ErrorCode::Unsupported,
      "FFmpeg собран с --enable-gpl, но MEDIAPLAYER_ENABLE_GPL_CODECS=OFF (LGPL-конфигурация обязательна по умолчанию)");
#endif
#if !MEDIAPLAYER_ENABLE_NONFREE_CODECS
  if (nonfree) return dom::fail<void>(dom::ErrorCode::Unsupported,
      "FFmpeg собран с --enable-nonfree, но MEDIAPLAYER_ENABLE_NONFREE_CODECS=OFF");
#endif
  return {};
}

void installAvLog() {
  av_log_set_level(AV_LOG_WARNING);
  av_log_set_callback([](void*, int level, const char* fmt, va_list vl) {
    if (level > av_log_get_level()) return;
    char buf[1024];
    vsnprintf(buf, sizeof(buf), fmt, vl);
    dom::log(std::string("ffmpeg: ") + buf);
  });
}

// ---- HW decode helpers ----
namespace {
	// Обход ICE GCC 16 (modules): конвертеры TU-local, владение сырыми указателями.
class SwrConverter {
public:
  SwrConverter() = default;
  ~SwrConverter() { if (swr_) swr_free(&swr_); }
  SwrConverter(const SwrConverter&) = delete;
  SwrConverter& operator=(const SwrConverter&) = delete;

  domain::Result<void> init(const AVFrame& in, int outRate, int outChannels, double speed) {
    const int effRate = int(double(in.sample_rate) * speed);
    const int layoutKey = in.ch_layout.u.mask ? int(in.ch_layout.u.mask) : in.ch_layout.nb_channels;
    if (swr_ && inRate_ == effRate && inFmt_ == in.format && outRate_ == outRate &&
        outCh_ == outChannels && inLayoutKey_ == layoutKey && speed_ == speed)
      return {};
    if (swr_) { swr_free(&swr_); swr_ = nullptr; }
    AVChannelLayout outLayout;
    av_channel_layout_default(&outLayout, outChannels);
    SwrContext* raw = nullptr;
    const int ret = swr_alloc_set_opts2(&raw, &outLayout, AV_SAMPLE_FMT_S16, outRate,
                                        &in.ch_layout, AVSampleFormat(in.format), effRate, 0, nullptr);
    if (ret < 0 || !raw)
      return domain::fail<void>(domain::ErrorCode::Codec, "swr_alloc_set_opts2");
    swr_ = raw;
    if (swr_init(swr_) < 0) {
      swr_free(&swr_); swr_ = nullptr;
      return domain::fail<void>(domain::ErrorCode::Codec, "swr_init");
    }
    inRate_ = effRate; inFmt_ = AVSampleFormat(in.format);
    outRate_ = outRate; outCh_ = outChannels; speed_ = speed; inLayoutKey_ = layoutKey;
    return {};
  }

  domain::Result<int> convert(const AVFrame& in, std::vector<std::byte>& out) {
    if (!swr_) return domain::fail<int>(domain::ErrorCode::Invalid, "swr not initialized");
    const int maxOut = int(av_rescale_rnd(swr_get_delay(swr_, inRate_) + in.nb_samples,
                                          outRate_, inRate_, AV_ROUND_UP));
    out.resize(std::size_t(maxOut) * std::size_t(outCh_) * 2);
    auto* outPtr = reinterpret_cast<std::uint8_t*>(out.data());
    const int n = swr_convert(swr_, &outPtr, maxOut,
                              const_cast<const std::uint8_t**>(in.extended_data), in.nb_samples);
    if (n < 0) return std::unexpected(avError(n));
    out.resize(std::size_t(n) * std::size_t(outCh_) * 2);
    return n;
  }
private:
  SwrContext* swr_ = nullptr;
  int outRate_ = 0, outCh_ = 0, inRate_ = 0;
  AVSampleFormat inFmt_ = AV_SAMPLE_FMT_NONE;
  double speed_ = 1.0;
  int inLayoutKey_ = 0;
};

class SwsConverter {
public:
  SwsConverter() = default;
  ~SwsConverter() { if (sws_) sws_freeContext(sws_); }
  SwsConverter(const SwsConverter&) = delete;
  SwsConverter& operator=(const SwsConverter&) = delete;

  domain::Result<void> init(int w, int h, AVPixelFormat fmt, int colorspace, int range) {
    if (sws_ && w_ == w && h_ == h && fmt_ == fmt) return {};
    if (sws_) { sws_freeContext(sws_); sws_ = nullptr; }
    SwsContext* raw = sws_getContext(w, h, fmt, w, h, AV_PIX_FMT_RGBA, SWS_BILINEAR,
                                     nullptr, nullptr, nullptr);
    if (!raw) return domain::fail<void>(domain::ErrorCode::Codec, "sws_getContext");
    sws_ = raw;
    const int* coef = sws_getCoefficients(colorspace == AVCOL_SPC_BT709 ? SWS_CS_ITU709 : SWS_CS_DEFAULT);
    const int srcRange = range == AVCOL_RANGE_JPEG ? 1 : 0;
    sws_setColorspaceDetails(sws_, coef, srcRange, sws_getCoefficients(SWS_CS_DEFAULT), 1, 0, 1 << 16, 1 << 16);
    w_ = w; h_ = h; fmt_ = fmt;
    return {};
  }

  domain::Result<void> convert(const AVFrame& in, video::VideoFrame& out) {
    if (!sws_) return domain::fail<void>(domain::ErrorCode::Invalid, "sws not initialized");
    out.width = in.width; out.height = in.height;
    out.rgba.resize(std::size_t(in.width) * std::size_t(in.height) * 4);
    std::uint8_t* dst[4] = {out.rgba.data(), nullptr, nullptr, nullptr};
    int dstStride[4] = {in.width * 4, 0, 0, 0};
    const int n = sws_scale(sws_, in.data, in.linesize, 0, in.height, dst, dstStride);
    if (n != in.height) return domain::fail<void>(domain::ErrorCode::Codec, "sws_scale incomplete");
    return {};
  }
private:
  SwsContext* sws_ = nullptr;
  int w_ = 0, h_ = 0;
  AVPixelFormat fmt_ = AV_PIX_FMT_NONE;
};

AVHWDeviceType preferredHwType() {
#if defined(_WIN32)
  return AV_HWDEVICE_TYPE_D3D11VA;
#elif defined(__APPLE__)
  return AV_HWDEVICE_TYPE_VIDEOTOOLBOX;
#else
  return AV_HWDEVICE_TYPE_VAAPI;
#endif
}
struct HwState { AVPixelFormat pixFmt = AV_PIX_FMT_NONE; };
AVPixelFormat getHwFormat(AVCodecContext* ctx, const AVPixelFormat* fmts) {
  auto* hw = static_cast<HwState*>(ctx->opaque);
  for (const AVPixelFormat* p = fmts; *p != AV_PIX_FMT_NONE; ++p)
    if (hw && *p == hw->pixFmt) return *p;
  return avcodec_default_get_format(ctx, fmts); // fallback: software
}
CodecPtr openDecoder(const StreamInfo& si, bool wantHw, BufferRefPtr& device, HwState& hw,
                     std::stop_token) {
  const AVCodec* codec = avcodec_find_decoder(si.params->codec_id);
  if (!codec) return nullptr;
  CodecPtr ctx(avcodec_alloc_context3(codec));
  if (!ctx) return nullptr;
  avcodec_parameters_to_context(ctx.get(), si.params.get());
  ctx->pkt_timebase = si.timeBase;
  ctx->thread_count = 0;
  if (wantHw && si.params->codec_type == AVMEDIA_TYPE_VIDEO) {
    const AVHWDeviceType type = preferredHwType();
    for (int i = 0;; ++i) {
      const AVCodecHWConfig* c = avcodec_get_hw_config(codec, i);
      if (!c) break;
      if ((c->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX) && c->device_type == type) {
        AVBufferRef* dev = nullptr;
        if (av_hwdevice_ctx_create(&dev, type, nullptr, nullptr, 0) >= 0) {
          device.reset(dev);
          hw.pixFmt = c->pix_fmt;
          ctx->opaque = &hw;
          ctx->get_format = &getHwFormat;
          ctx->hw_device_ctx = av_buffer_ref(dev);
        } else {
          dom::log("HW decode unavailable, falling back to software");
        }
        break;
      }
    }
  }
  if (avcodec_open2(ctx.get(), codec, nullptr) < 0) return nullptr;
  return ctx;
}
double framePts(const AVFrame* f, AVRational tb) {
  const auto ts = f->best_effort_timestamp;
  return ts == AV_NOPTS_VALUE ? 0.0 : static_cast<double>(ts) * av_q2d(tb);
}
} // namespace

FFmpegBackend::FFmpegBackend(application::IAudioSink& a, application::IVideoSink& v,
	                         audio::VisualizationTap& tap, application::BackendEvents ev)
	: audioSink_(a), videoSink_(v), tap_(tap), events_(std::move(ev)) {}

FFmpegBackend::~FFmpegBackend() {
	stop();
}
void FFmpegBackend::pause() {
	paused_ = true;
	audioSink_.pause();
	wallClock_.pause();
}
void FFmpegBackend::resume() {
	paused_ = false;
	audioSink_.resume();
	wallClock_.resume();
}

void FFmpegBackend::stop() {
  stopSrc_.request_stop();                 // будим interrupt_callback и циклы воркеров
  audioPkts_.close(); videoPkts_.close();
  audioFrames_.close(); videoFrames_.close();
  demux_ = {}; audioDec_ = {}; videoDec_ = {}; audioRen_ = {}; videoRen_ = {}; // join
  videoSink_.clear();
}

dom::Result<dom::MediaInfo> FFmpegBackend::open(const std::filesystem::path& path, bool hw) {
  stop();
  // КЛЮЧЕВОЕ: stop() перевёл stopSrc_ в requested. Для нового трека нужен СВЕЖИЙ
  // stop-источник, иначе interrupt_callback мгновенно вернёт 1 и probe даст AVERROR_EXIT.
  stopSrc_ = std::stop_source{};

  if (auto lic = checkLicenseConfiguration(); !lic) return std::unexpected(lic.error());
  auto in = openAvInput(path, stopSrc_.get_token());
  if (!in) return std::unexpected(in.error());
  if (int ret = avformat_find_stream_info((*in)->raw(), nullptr); ret < 0)
    return std::unexpected(avError(ret));

  AVFormatContext* fmt = (*in)->raw();
  const int aIdx = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
  const int vIdx = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
  if (aIdx < 0 && vIdx < 0)
    return dom::fail<dom::MediaInfo>(dom::ErrorCode::Format, "No audio/video streams");

  info_ = {};
  if (aIdx >= 0) { audioStream_ = copyStreamInfo(fmt->streams[aIdx]); info_.hasAudio = true; }
  else audioStream_ = StreamInfo{};
  if (vIdx >= 0) {
    videoStream_ = copyStreamInfo(fmt->streams[vIdx]);
    info_.hasVideo = true;
    info_.width = videoStream_.params->width;
    info_.height = videoStream_.params->height;
  } else videoStream_ = StreamInfo{};
  info_.duration = fmt->duration > 0 ? double(fmt->duration) / AV_TIME_BASE : 0.0;

  path_ = path;
  hwRequested_ = hw;
  auto fmtRes = audioSink_.open(outFmt_);
  if (!fmtRes) return std::unexpected(fmtRes.error());
  outFmt_ = *fmtRes;
  opened_ = true;
  return info_;
}

void FFmpegBackend::start() {
  if (!opened_) return;
  if (stopSrc_.stop_requested()) stopSrc_ = std::stop_source{};

  audioPkts_.reopen(); videoPkts_.reopen();
  audioFrames_.reopen(); videoFrames_.reopen();
  serial_ = 0; seekReq_ = -1.0; paused_ = false;
  audioDone_ = false; videoDone_ = false;
  tap_.reset();
  wallClock_.reset(0.0);
  wallClock_.speed = speed_.load();
  audioClock_.speed = speed_.load();
  audioClock_.reset(0.0, 0);

  // Один stop-источник на все потоки: stop() гарантированно их будит.
  const auto tok = stopSrc_.get_token();
  demux_ = std::jthread([this, tok](std::stop_token) { demuxLoop(tok); });
  if (info_.hasAudio) {
    audioDec_ = std::jthread([this, tok](std::stop_token) { decodeLoop(tok, false); });
    audioRen_ = std::jthread([this, tok](std::stop_token) { audioRenderLoop(tok); });
  }
  if (info_.hasVideo) {
    videoDec_ = std::jthread([this, tok](std::stop_token) { decodeLoop(tok, true); });
    videoRen_ = std::jthread([this, tok](std::stop_token) { videoRenderLoop(tok); });
  }
}

void FFmpegBackend::seek(double seconds) {
	if (!opened_)
		return;
	seekReq_ = seconds < 0 ? 0.0 : seconds;
	audioPkts_.clear();
	videoPkts_.clear(); // разбудить demux, если он ждёт места
}

void FFmpegBackend::setSpeed(double s) {
	speed_ = s;
	wallClock_.speed = s;
}

double FFmpegBackend::position() const {
	if (!opened_)
		return 0.0;
	const double p = masterPosition();
	return info_.duration > 0 ? std::clamp(p, 0.0, info_.duration) : std::max(0.0, p);
}
bool FFmpegBackend::eofReached() const {
	return opened_ && (!info_.hasAudio || audioDone_) && (!info_.hasVideo || videoDone_);
}
// ---- Demux thread ----
void FFmpegBackend::demuxLoop(std::stop_token st) {
	auto in = openAvInput(path_, st);
	if (!in) {
		if (events_.onError)
			events_.onError(in.error());
		return;
	}
	AVFormatContext* fmt = (*in)->raw();
	bool eofSent = false;
	const auto abortPush = [this] { return seekReq_.load() >= 0.0; };
	while (!st.stop_requested()) {
		const double req = seekReq_.exchange(-1.0);
		if (req >= 0.0) {
			const auto ts = static_cast<std::int64_t>(req * AV_TIME_BASE);
			if (av_seek_frame(fmt, -1, ts, AVSEEK_FLAG_BACKWARD) < 0)
				dom::log("av_seek_frame failed");
			audioPkts_.clear();
			videoPkts_.clear();
			serial_.fetch_add(1);
			audioDone_ = false;
			videoDone_ = false;
			eofSent = false;
			if (!info_.hasAudio) {
				wallClock_.reset(req);
			}
			continue;
		}
		PacketPtr pkt = makePacket();
		const int ret = av_read_frame(fmt, pkt.get());
		if (ret == AVERROR_EOF || (ret < 0 && ret != AVERROR(EAGAIN))) {
			if (ret < 0 && ret != AVERROR_EOF && ret != AVERROR_EXIT && !st.stop_requested())
				dom::log("demux error: " + avError(ret).message);
			if (!eofSent) {
				audioPkts_.push(nullptr, serial_, 0, st);
				videoPkts_.push(nullptr, serial_, 0, st);
				eofSent = true;
			}
			std::this_thread::sleep_for(10ms);
			continue;
		}
		if (ret < 0)
			continue;
		const int ser = serial_.load();
		if (info_.hasAudio && pkt->stream_index == audioStream_.index) {
			if (const std::size_t bytes = static_cast<std::size_t>(pkt->size) + 64;
				!audioPkts_.push(std::move(pkt), ser, bytes, st, abortPush))
				break;
		} else if (info_.hasVideo && pkt->stream_index == videoStream_.index) {
			if (const std::size_t bytes = static_cast<std::size_t>(pkt->size) + 64;
				!videoPkts_.push(std::move(pkt), ser, bytes, st, abortPush))
				break;
		}
	}
}

// ---- Decode threads (audio/video) ----
void FFmpegBackend::decodeLoop(std::stop_token st, bool video) {
	auto& pktQ = video ? videoPkts_ : audioPkts_;
	auto& frameQ = video ? videoFrames_ : audioFrames_;
	const StreamInfo& si = video ? videoStream_ : audioStream_;
	BufferRefPtr device;
	HwState hw;
	CodecPtr const ctx = openDecoder(si, video && hwRequested_, device, hw, st);
	if (!ctx) {
		if (events_.onError)
			events_.onError(dom::makeError(dom::ErrorCode::Codec, "avcodec_open2 failed"));
		frameQ.push(nullptr, serial_, 0, st);
		return;
	}
	FramePtr swFrame = makeFrame();
	int lastSerial = -1;
	bool drained = false;
	int errorStreak = 0;
	while (!st.stop_requested()) {
		BoundedQueue<PacketPtr>::Item item;
		if (!pktQ.pop(item, st))
			break;
		if (item.serial != lastSerial) {
			avcodec_flush_buffers(ctx.get());
			lastSerial = item.serial;
			drained = false;
			errorStreak = 0;
		}
		const int sret = avcodec_send_packet(ctx.get(), item.value.get()); // nullptr = drain
		if (sret < 0 && sret != AVERROR(EAGAIN) && sret != AVERROR_EOF) {
			if (++errorStreak > 100) {
				if (events_.onError)
					events_.onError(avError(sret));
				frameQ.push(nullptr, lastSerial, 0, st);
				drained = true;
			}
			continue;
		}
		for (;;) {
			FramePtr frame = makeFrame();
			const int rret = avcodec_receive_frame(ctx.get(), frame.get());
			if (rret == AVERROR(EAGAIN) || rret == AVERROR_EOF) {
				if (rret == AVERROR_EOF && !item.value)
					drained = true;
				break;
			}
			if (rret < 0) {
				dom::log("decode: " + avError(rret).message);
				break;
			}
			errorStreak = 0;
			std::size_t bytes = 0;
			if (video) {
				if (frame->format == hw.pixFmt && hw.pixFmt != AV_PIX_FMT_NONE) {
					swFrame = makeFrame();
					if (av_hwframe_transfer_data(swFrame.get(), frame.get(), 0) < 0) {
						dom::log("hwframe transfer failed");
						continue;
					}
					swFrame->best_effort_timestamp = frame->best_effort_timestamp;
					frame = std::move(swFrame);
				}
				bytes = static_cast<std::size_t>(frame->width) *
					    static_cast<std::size_t>(frame->height) * 2;
			} else {
				bytes = static_cast<std::size_t>(frame->nb_samples) *
					    static_cast<std::size_t>(frame->ch_layout.nb_channels) * 2;
			}
			if (!frameQ.push(std::move(frame), lastSerial, bytes, st))
				return;
		}
		if (!item.value && drained) {
			if (!frameQ.push(nullptr, lastSerial, 0, st))
				return;
			// Ждём новый serial (seek/repeat) — поток остаётся живым.
			while (!st.stop_requested() && serial_.load() == lastSerial)
				std::this_thread::sleep_for(10ms);
			drained = false;
		}
	}
}

// ---- Audio render: swr -> tap -> Qt sink; audio master clock ----
void FFmpegBackend::audioRenderLoop(std::stop_token st) {
	SwrConverter swr;
	std::vector<std::byte> pcm;
	int lastSerial = -1;
	double swrSpeed = speed_.load();
	while (!st.stop_requested()) {
		BoundedQueue<FramePtr>::Item item;
		if (!audioFrames_.pop(item, st))
			break;
		const int cur = serial_.load();
		if (item.serial != cur)
			continue; // устаревший кадр после seek
		if (item.serial != lastSerial) {
			lastSerial = item.serial;
			audioSink_.flush();
			tap_.reset();
			const double pts = item.value ? framePts(item.value.get(), audioStream_.timeBase) : 0.0;
			audioClock_.reset(pts, 0);
			swrSpeed = speed_.load();
			audioClock_.speed = swrSpeed;
		}
		if (!item.value) { // EOS: дождаться проигрывания буфера устройства
			while (!st.stop_requested() && serial_.load() == cur && audioSink_.pendingBytes() > 0)
				std::this_thread::sleep_for(20ms);
			if (serial_.load() == cur)
				audioDone_ = true;
			continue;
		}
		if (const double wantSpeed = speed_.load();
			wantSpeed != swrSpeed) { // rebase часов, чтобы позиция не прыгнула
			const double pos = audioClock_.at(audioSink_.processedUSecs());
			audioClock_.reset(pos, audioSink_.processedUSecs());
			swrSpeed = wantSpeed;
			audioClock_.speed = swrSpeed;
		}
		if (auto r = swr.init(*item.value, outFmt_.sampleRate, outFmt_.channels, swrSpeed); !r) {
			dom::log(r.error().message);
			continue;
		}
		auto n = swr.convert(*item.value, pcm);
		if (!n) {
			dom::log(n.error().message);
			continue;
		}
		tap_.push(std::span(reinterpret_cast<const std::int16_t*>(pcm.data()), pcm.size() / 2),
			      outFmt_.channels);
		std::size_t off = 0;
		while (off < pcm.size() && !st.stop_requested() && serial_.load() == cur) {
			const std::size_t freeB = audioSink_.writable();
			if (freeB == 0) {
				std::this_thread::sleep_for(2ms);
				continue;
			}
			const std::size_t chunk = std::min(freeB, pcm.size() - off);
			audioSink_.write(std::span<const std::byte>(pcm.data() + off, chunk));
			off += chunk;
		}
	}
}

// ---- Video render: sync к audio master clock, frame dropping, sws -> GL ----
void FFmpegBackend::videoRenderLoop(std::stop_token st) {
	SwsConverter sws;
	//int lastSerial = -1;
	while (!st.stop_requested()) {
		BoundedQueue<FramePtr>::Item item;
		if (!videoFrames_.pop(item, st))
			break;
		const int cur = serial_.load();
		if (item.serial != cur)
			continue;
		//lastSerial = item.serial;
		if (!item.value) {
			videoDone_ = true;
			continue;
		}
		const double pts = framePts(item.value.get(), videoStream_.timeBase);
		double diff = pts - masterPosition();
		if (diff < -0.08 && videoFrames_.size() > 0)
			continue; // отстаём — дропаем кадр
		if (diff > 0.005 && diff < 1.0) {
			const auto deadline = std::chrono::steady_clock::now() +
				                  std::chrono::milliseconds(static_cast<int>(diff * 1000));
			while (!st.stop_requested() && serial_.load() == cur &&
				   std::chrono::steady_clock::now() < deadline && !paused_.load())
				std::this_thread::sleep_for(5ms);
			if (serial_.load() != cur)
				continue;
		}
		while (paused_.load() && !st.stop_requested() && serial_.load() == cur)
			std::this_thread::sleep_for(20ms);
		if (st.stop_requested() || serial_.load() != cur)
			continue;
		if (auto r = sws.init(item.value->width, item.value->height,
			                  static_cast<AVPixelFormat>(item.value->format),
			                  item.value->colorspace, item.value->color_range);
			!r) {
			dom::log(r.error().message);
			continue;
		}
		auto out = std::make_shared<video::VideoFrame>();
		out->pts = pts;
		if (auto r = sws.convert(*item.value, *out); !r) {
			dom::log(r.error().message);
			continue;
		}
		videoSink_.present(std::move(out));
	}
}

double FFmpegBackend::masterPosition() const {
	if (info_.hasAudio)
		return audioClock_.at(audioSink_.processedUSecs());
	return wallClock_.at();
}
} // namespace mp::ffmpeg
