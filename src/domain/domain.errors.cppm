module;
#include <expected>
#include <functional>
#include <source_location>
#include <string>
#include <string_view>
#include <utility>
/// @file Типизированные ошибки и логирование с std::source_location.
export module mediaplayer.domain:errors;

export namespace mp::domain {

enum class ErrorCode { FileNotFound, Io, Format, Codec, Unsupported, Cancelled, Lua, LuaLimit, Csv, Artwork, Playlist, Settings, Invalid };

/// Иммутабельная ошибка: код, сообщение, место возникновения.
struct Error {
  ErrorCode code;
  std::string message;
  std::source_location loc;
};

template <class T> using Result = std::expected<T, Error>;

inline Error makeError(ErrorCode c, std::string msg,
                       std::source_location loc = std::source_location::current()) {
  return Error{c, std::move(msg), loc};
}
template <class T>
inline Result<T> fail(ErrorCode c, std::string msg,
                      std::source_location loc = std::source_location::current()) {
  return std::unexpected(makeError(c, std::move(msg), loc));
}

using LogFn = std::function<void(std::string_view)>;
/// Единая точка установки лог-синка (GUI ставит qWarning-мост). Вызывать до старта потоков.
inline LogFn& logSinkRef() { static LogFn fn; return fn; }
inline void setLogSink(LogFn fn) { logSinkRef() = std::move(fn); }
inline void log(std::string_view msg, std::source_location loc = std::source_location::current()) {
  if (auto& fn = logSinkRef()) {
    std::string s = std::string(loc.file_name()) + ":" + std::to_string(loc.line()) + " " + std::string(msg);
    fn(s);
  }
}
} // namespace mp::domain