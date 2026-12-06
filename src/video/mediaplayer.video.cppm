module;
#include <algorithm>
#include <cstdint>
#include <memory>
#include <vector>
/// @file mediaplayer.video — кадры RGBA и геометрия letterbox. Без Qt/GL.
export module mediaplayer.video;

export namespace mp::video {

/// Неизменяемый кадр для рендера; владеет буфером RGBA (w*h*4).
struct VideoFrame {
  int width = 0, height = 0;
  double pts = 0.0;
  std::vector<std::uint8_t> rgba;
};
using VideoFramePtr = std::shared_ptr<const VideoFrame>;

struct VideoRect { double x, y, w, h; };

/// Вписывает src в dst с сохранением пропорций (чёрные поля).
inline VideoRect letterbox(int sw, int sh, int dw, int dh) {
  if (sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) return {0, 0, 0, 0};
  const double s = std::min(static_cast<double>(dw) / sw, static_cast<double>(dh) / sh);
  const double w = sw * s, h = sh * s;
  return {(dw - w) / 2.0, (dh - h) / 2.0, w, h};
}
} // namespace mp::video