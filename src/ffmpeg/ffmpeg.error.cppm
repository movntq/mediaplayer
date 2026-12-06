module;
#include "av_headers.h"
#include <array>
#include <source_location>
#include <string>
export module mediaplayer.ffmpeg:error;
import mediaplayer.domain;

export namespace mp::ffmpeg {

/// Отрицательный AVERROR -> domain::Error с текстом av_strerror.
	inline domain::Error avError(int err, std::source_location loc = std::source_location::current()) {
	std::array<char, AV_ERROR_MAX_STRING_SIZE> buf = {};
	av_strerror(err, buf.data(), buf.size());
	const auto code =
		err == AVERROR_EXIT ? domain::ErrorCode::Cancelled : domain::ErrorCode::Codec;
	return domain::makeError(
		code, std::string(buf.data(), buf.size()) + " (avcode " + std::to_string(err) + ")", loc);
}

/// Перенаправляет av_log в domain::log. Вызывать один раз при старте.
void installAvLog();
/// Проверяет, что конфигурация FFmpeg соответствует опциям GPL/nonfree (строгий режим).
domain::Result<void> checkLicenseConfiguration();
} // namespace mp::ffmpeg
