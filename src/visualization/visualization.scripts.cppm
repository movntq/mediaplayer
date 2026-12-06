module;
#include <string_view>
/// @file Встроенные Lua-визуализации (совместимы с Lua 5.4 и 5.5).
export module mediaplayer.visualization:scripts;

export namespace mp::visualization {

inline constexpr std::string_view kWaveform = R"lua(
-- Waveform: полилиния по сэмплам
function draw(input)
  local out = {}
  local n = #input.waveform
  local mid = input.height * 0.5
  local pts = {}
  for i = 1, n do
    pts[#pts+1] = (i - 1) / (n - 1) * input.width
    pts[#pts+1] = mid - input.waveform[i] * mid * 0.9
  end
  out[#out+1] = { cmd = "line", x1 = 0, y1 = mid, x2 = input.width, y2 = mid, color = 0x334455FF }
  out[#out+1] = { cmd = "poly", pts = pts, color = 0x4FC3F7FF }
  return out
end
)lua";

inline constexpr std::string_view kSpectrumBars = R"lua(
-- Spectrum bars: 48 столбиков
function draw(input)
  local out = {}
  local bars = 48
  local bw = input.width / bars
  for i = 1, bars do
    local idx = math.floor((i - 1) / bars * #input.spectrum) + 1
    local v = input.spectrum[idx] or 0
    local h = math.max(2, v * input.height * 0.95)
    local g = math.floor(120 + 135 * v)
    out[#out+1] = { cmd = "rect", x = (i-1)*bw + 1, y = input.height - h,
                    w = bw - 2, h = h, color = 0x26 * 0x1000000 + g * 0x10000 + 0xD0 * 0x100 + 0xFF }
  end
  return out
end
)lua";

inline constexpr std::string_view kRadial = R"lua(
-- Radial spectrum: лучи по окружности
function draw(input)
  local out = {}
  local cx, cy = input.width / 2, input.height / 2
  local r0 = math.min(cx, cy) * 0.35
  local rmax = math.min(cx, cy) * 0.95
  local n = #input.spectrum
  out[#out+1] = { cmd = "ellipse", x = cx - r0, y = cy - r0, w = r0*2, h = r0*2, color = 0x37474FFF }
  for i = 1, n do
    local a = (i - 1) / n * 2 * math.pi
    local r1 = r0 + (input.spectrum[i] or 0) * (rmax - r0)
    out[#out+1] = { cmd = "line",
      x1 = cx + math.cos(a) * r0, y1 = cy + math.sin(a) * r0,
      x2 = cx + math.cos(a) * r1, y2 = cy + math.sin(a) * r1,
      color = 0x80DEEAFF }
  end
  return out
end
)lua";
} // namespace mp::visualization