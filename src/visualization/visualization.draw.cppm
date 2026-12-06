module;
#include <cstdint>
#include <vector>
export module mediaplayer.visualization:draw;

export namespace mp::visualization {

/// Команда рисования в пиксельных координатах виджета. Валидируется хостом (finite, лимиты).
struct DrawCmd {
  enum class Kind { Rect, Ellipse, Line, Polyline };
  Kind kind = Kind::Rect;
  double a = 0, b = 0, c = 0, d = 0; ///< rect/ellipse: x,y,w,h; line: x1,y1,x2,y2
  std::uint32_t rgba = 0xFFFFFFFF;
  std::vector<double> pts; ///< polyline: x0,y0,x1,y1,...
};
struct DrawList {
  std::vector<DrawCmd> cmds;
  static constexpr std::size_t kMaxCmds = 4096;
};
} // namespace mp::visualization