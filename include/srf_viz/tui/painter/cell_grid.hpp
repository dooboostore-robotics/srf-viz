#pragma once
// 글자 칸의 네모: 칸마다 글자 · 색 · 꾸밈을 정하고 한 번에 화면에 옮긴다 (칸마다 FTXUI 요소를 만들지 않는다). 그림을 그리는 부품들의 바탕.
#include <ftxui/dom/elements.hpp>

#include <string>
#include <vector>

#include "srf_viz/tui/style.hpp"

namespace srf_viz::tui {

struct GridCell {
  std::string glyph = " ";  // 한 칸 글자. "" = 앞 칸의 두 칸 글자가 차지한 자리
  ftxui::Color fg = ftxui::Color::Default;
  ftxui::Color bg = ftxui::Color::Default;
  bool bold = false;
  bool dim = false;
  bool inverted = false;
  bool underlined = false;

  void tone(core::Tone tone);  // 글자색 · 꾸밈을 뜻으로 (tone_style 과 같다)
};

// 색을 낼 수 없는 터미널인가 (앱이 시작할 때 Terminal::SetColorSupport 로 정한 것). 색으로만 말하는 부품은 이때 진하기 (░▒▓█) · 높이로 바꿔 그린다
[[nodiscard]] bool colorless();

class CellGrid {
 public:
  CellGrid(int cols, int rows);

  [[nodiscard]] int cols() const { return cols_; }
  [[nodiscard]] int rows() const { return rows_; }
  // 밖이면 nullptr
  [[nodiscard]] GridCell* at(int col, int row);
  // 한글은 두 칸. 오른쪽 끝에 넘치면 거기서 멈춘다. 다음 칸을 돌려준다
  int text(int col, int row, std::string_view text, core::Tone tone = core::Tone::Normal, bool bold = false);
  // 크기가 정해진 요소 (복사본이라 뒤에 고쳐도 안 바뀐다)
  [[nodiscard]] ftxui::Element element(int row = -1) const;  // row 0.. = 그 줄 하나만

 private:
  int cols_, rows_;
  std::vector<GridCell> cells_;
};

}  // namespace srf_viz::tui
