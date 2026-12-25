#include "srf_viz/tui/painter/color_cell.hpp"

#include <bit>
#include <cmath>
#include <limits>

namespace srf_viz::tui {

namespace {
// 1/4 블록: 비트 왼위 1 · 오른위 2 · 왼아래 4 · 오른아래 8
constexpr std::array<const char*, 16> kQuad = {" ", "▘", "▝", "▀", "▖", "▌", "▞", "▛", "▗", "▚", "▐", "▜", "▄", "▙", "▟", "█"};

// mask 에 든 점들의 평균색 (색 있는 점이 없으면 nullopt)
std::optional<core::Color> mean(const ColorDots& dots, unsigned mask) {
  int r = 0, g = 0, b = 0, n = 0;
  for (unsigned i = 0; i < 4; ++i) {
    if ((mask >> i & 1U) == 0 || !dots[i]) continue;
    r += dots[i]->r, g += dots[i]->g, b += dots[i]->b, ++n;
  }
  if (n == 0) return std::nullopt;
  const auto part = [n](int sum) { return static_cast<std::uint8_t>((sum + n / 2) / n); };
  return core::Color{part(r), part(g), part(b)};
}

double error(const ColorDots& dots, unsigned mask, const std::optional<core::Color>& color) {
  double sum = 0.0;
  for (unsigned i = 0; i < 4; ++i) {
    if ((mask >> i & 1U) == 0 || !dots[i] || !color) continue;
    const double r = dots[i]->r - color->r, g = dots[i]->g - color->g, b = dots[i]->b - color->b;
    sum += r * r + g * g + b * b;
  }
  return sum;
}

ColorCell split(const ColorDots& dots, unsigned front) {
  auto fg = mean(dots, front), bg = mean(dots, ~front & 15U);
  if (front == 0 || front == 15 || fg == bg) return {" ", std::nullopt, mean(dots, 15)};
  if (!fg) return {kQuad[~front & 15U], bg, std::nullopt};  // 터미널 바탕은 바탕으로만 낼 수 있다
  return {kQuad[front], fg, bg};
}

unsigned colored(const ColorDots& dots) {
  unsigned mask = 0;
  for (unsigned i = 0; i < 4; ++i) mask |= dots[i] ? 1U << i : 0U;
  return mask;
}
}  // namespace

const char* quarter_blocks(std::uint8_t dots) { return kQuad[dots & 15U]; }

ColorCell color_cell(const ColorDots& dots, std::uint8_t keep) {
  if (keep != 0) return split(dots, keep & 15U);
  if (const unsigned mask = colored(dots); mask != 15) return split(dots, mask);  // 지도 밖이 섞인 칸: 안과 밖으로 나눈다
  unsigned best = 0;
  double least = error(dots, 15, mean(dots, 15));
  for (unsigned front = 1; front < 8 && least > 0.0; ++front) {
    const double e = error(dots, front, mean(dots, front)) + error(dots, ~front & 15U, mean(dots, ~front & 15U));
    if (e < least) least = e, best = front;
  }
  return split(dots, best);
}

const char* shade(const ColorDots& dots) {
  static constexpr std::array<const char*, 5> kShade = {" ", "░", "▒", "▓", "█"};
  const auto color = mean(dots, 15);
  return color ? kShade[static_cast<std::size_t>((color->r * 3 + color->g * 6 + color->b) / 10 * 5 / 256)] : " ";
}

ftxui::Element ColorCanvas::element() const {
  CellGrid grid(cols_, rows_);
  for (int row = 0; row < rows_; ++row) {
    for (int col = 0; col < cols_; ++col) {
      const ColorDots& dots = dots_[static_cast<std::size_t>(row * cols_ + col)];
      GridCell& out = *grid.at(col, row);
      if (colorless()) {
        out.glyph = shade(dots);
        continue;
      }
      const ColorCell cell = color_cell(dots);
      out.glyph = cell.glyph;
      if (cell.fg) out.fg = to_color(*cell.fg);
      if (cell.bg) out.bg = to_color(*cell.bg);
    }
  }
  return grid.element();
}

}  // namespace srf_viz::tui
