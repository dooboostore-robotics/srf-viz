#pragma once
// 점자 그림판: 한 글자 = 가로 2 × 세로 4 점 (점은 거의 정사각형). 가는 선 · 흐르는 값 · 물결. 한 글자의 점은 모두 한 색이다 (나중 것이 이긴다).
#include "srf_viz/tui/painter/cell_grid.hpp"

#include <cstdint>
#include <vector>

namespace srf_viz::tui {

[[nodiscard]] std::uint8_t braille_bit(int dx, int dy);  // 글자 안의 점 (dx 0..1, dy 0..3)
[[nodiscard]] std::string braille_glyph(std::uint8_t bits);

class DotCanvas {
 public:
  DotCanvas(int cols, int rows);

  [[nodiscard]] int width() const { return grid_.cols() * 2; }
  [[nodiscard]] int height() const { return grid_.rows() * 4; }
  void dot(int x, int y, core::Tone tone);  // 왼쪽 위가 0,0. 밖이면 아무것도 안 한다
  void line(int x0, int y0, int x1, int y1, core::Tone tone);
  // 점을 덮는 글 (숫자 · 이름), 글자 칸 자리
  void text(int col, int row, std::string_view text, core::Tone tone, bool bold = false);
  [[nodiscard]] ftxui::Element element(int row = -1) const { return grid_.element(row); }

 private:
  CellGrid grid_;
  std::vector<std::uint8_t> bits_;
};

}  // namespace srf_viz::tui
