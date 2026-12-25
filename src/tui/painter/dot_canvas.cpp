#include "srf_viz/tui/painter/dot_canvas.hpp"

#include <algorithm>
#include <cstdlib>

namespace srf_viz::tui {

std::uint8_t braille_bit(int dx, int dy) {
  static constexpr std::uint8_t kBits[4][2] = {{0x01, 0x08}, {0x02, 0x10}, {0x04, 0x20}, {0x40, 0x80}};
  return kBits[dy][dx];
}

std::string braille_glyph(std::uint8_t bits) {  // U+2800 + bits
  return {'\xE2', static_cast<char>(0xA0 | (bits >> 6)), static_cast<char>(0x80 | (bits & 0x3F))};
}

DotCanvas::DotCanvas(int cols, int rows)
    : grid_(cols, rows), bits_(static_cast<std::size_t>(grid_.cols()) * static_cast<std::size_t>(grid_.rows())) {}

void DotCanvas::dot(int x, int y, core::Tone tone) {
  if (x < 0 || y < 0 || x >= width() || y >= height()) return;
  auto& bits = bits_[static_cast<std::size_t>(y / 4 * grid_.cols() + x / 2)];
  bits |= braille_bit(x % 2, y % 4);
  GridCell& cell = *grid_.at(x / 2, y / 4);
  cell.glyph = braille_glyph(bits);
  cell.tone(tone);
}

void DotCanvas::line(int x0, int y0, int x1, int y1, core::Tone tone) {
  const int steps = std::max({1, std::abs(x1 - x0), std::abs(y1 - y0)});
  for (int i = 0; i <= steps; ++i) dot(x0 + (x1 - x0) * i / steps, y0 + (y1 - y0) * i / steps, tone);
}

void DotCanvas::text(int col, int row, std::string_view text, core::Tone tone, bool bold) { grid_.text(col, row, text, tone, bold); }

}  // namespace srf_viz::tui
