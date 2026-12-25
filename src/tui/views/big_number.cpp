#include "srf_viz/tui/views/big_number.hpp"

#include <array>

#include "srf_viz/tui/painter/cell_grid.hpp"

namespace srf_viz::tui {

namespace {
constexpr int kDots = 6;  // 세로 점 (반 블록 두 점 × 세 줄)
struct Shape {
  char key;
  std::array<std::string_view, kDots> rows;
};
// 모서리를 깎은 4×6 글자꼴
constexpr std::array<Shape, 14> kShapes = {{
    {'0', {".##.", "#..#", "#..#", "#..#", "#..#", ".##."}},
    {'1', {".#", "##", ".#", ".#", ".#", ".#"}},
    {'2', {"###.", "...#", "..#.", ".#..", "#...", "####"}},
    {'3', {"###.", "...#", ".##.", "...#", "...#", "###."}},
    {'4', {"#..#", "#..#", "#..#", "####", "...#", "...#"}},
    {'5', {"####", "#...", "###.", "...#", "...#", "###."}},
    {'6', {".##.", "#...", "###.", "#..#", "#..#", ".##."}},
    {'7', {"####", "...#", "..#.", "..#.", ".#..", ".#.."}},
    {'8', {".##.", "#..#", ".##.", "#..#", "#..#", ".##."}},
    {'9', {".##.", "#..#", "#..#", ".###", "...#", ".##."}},
    {'.', {".", ".", ".", ".", ".", "#"}},
    {'-', {"...", "...", "###", "...", "...", "..."}},
    {'%', {"#..#", "...#", "..#.", ".#..", "#...", "#..#"}},
    {':', {".", "#", ".", ".", "#", "."}},
}};

const Shape* shape(char key) {
  for (const auto& s : kShapes) {
    if (s.key == key) return &s;
  }
  return nullptr;
}
}  // namespace

int big_number_width(std::string_view text) {
  int width = 0;
  for (char c : text) {
    const Shape* s = shape(c);
    width += (s == nullptr ? 2 : static_cast<int>(s->rows[0].size())) + 1;
  }
  return width > 0 ? width - 1 : 0;
}

ftxui::Element big_number(std::string_view text, core::Tone tone) {
  CellGrid grid(big_number_width(text), kBigRows);
  int left = 0;
  for (char c : text) {
    const Shape* s = shape(c);
    const int width = s == nullptr ? 2 : static_cast<int>(s->rows[0].size());
    for (int row = 0; s != nullptr && row < kBigRows; ++row) {
      for (int x = 0; x < width; ++x) {
        const auto on = [&](int y) { return s->rows[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)] == '#'; };
        const bool top = on(row * 2), bottom = on(row * 2 + 1);
        GridCell& cell = *grid.at(left + x, row);
        cell.tone(tone);
        cell.glyph = top && bottom ? "█" : top ? "▀" : bottom ? "▄" : " ";
      }
    }
    left += width + 1;
  }
  return grid.element();
}

}  // namespace srf_viz::tui
