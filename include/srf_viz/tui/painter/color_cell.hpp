#pragma once
// 색 점 2×2 를 글자 한 칸으로. 글자 하나는 색이 둘뿐이라 (글자색 · 바탕색), 넷을 두 묶음으로 나누는 일곱 가지 1/4 블록 중 색이 가장 덜 틀리는 것을 고른다.
//   색이 둘 이하면 그대로 (1/4 블록), 셋 이상이면 가까운 색끼리 묶인다. 위아래 반 블록 ▀ 도 일곱 중 하나라 이보다 나쁠 수 없다.
#include <array>
#include <cstdint>
#include <optional>

#include "srf_viz/core/map/geometry.hpp"
#include "srf_viz/tui/painter/cell_grid.hpp"

namespace srf_viz::tui {

// 점 차례: 왼위 · 오른위 · 왼아래 · 오른아래. nullopt = 터미널 바탕 그대로
using ColorDots = std::array<std::optional<core::Color>, 4>;

struct ColorCell {
  const char* glyph = " ";
  std::optional<core::Color> fg, bg;
};

// keep = 꼭 제 모양 · 제 색으로 남아야 하는 점들의 비트 (벽) — 나머지 점들이 한 색으로 섞인다
[[nodiscard]] ColorCell color_cell(const ColorDots& dots, std::uint8_t keep = 0);
// 그 점들만 칠한 1/4 블록 글자 (비트 차례는 ColorDots 와 같다)
[[nodiscard]] const char* quarter_blocks(std::uint8_t dots);
// 색 없이: 네 점의 밝기를 진하기로 (어두움 " " → 밝음 "█"). 점이 없으면 " "
[[nodiscard]] const char* shade(const ColorDots& dots);

// 이어지는 값의 그림 (카메라 · 깊이 · 열 지도): 색 점 cols*2 × rows*2
class ColorCanvas {
 public:
  ColorCanvas(int cols, int rows) : cols_(std::max(1, cols)), rows_(std::max(1, rows)), dots_(static_cast<std::size_t>(cols_) * static_cast<std::size_t>(rows_)) {}

  [[nodiscard]] int width() const { return cols_ * 2; }
  [[nodiscard]] int height() const { return rows_ * 2; }
  void dot(int x, int y, core::Color color) {
    if (x < 0 || y < 0 || x >= width() || y >= height()) return;
    dots_[static_cast<std::size_t>(y / 2 * cols_ + x / 2)][static_cast<std::size_t>(y % 2 * 2 + x % 2)] = color;
  }
  [[nodiscard]] ftxui::Element element() const;

 private:
  int cols_, rows_;
  std::vector<ColorDots> dots_;
};

}  // namespace srf_viz::tui
