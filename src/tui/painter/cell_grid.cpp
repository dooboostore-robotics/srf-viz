#include "srf_viz/tui/painter/cell_grid.hpp"

#include <algorithm>

#include <ftxui/dom/node.hpp>
#include <ftxui/screen/string.hpp>
#include <ftxui/screen/terminal.hpp>

namespace srf_viz::tui {

namespace {
class GridNode final : public ftxui::Node {
 public:
  GridNode(int cols, int rows, std::vector<GridCell> cells) : cols_(cols), rows_(rows), cells_(std::move(cells)) {}

  void ComputeRequirement() override {
    requirement_.min_x = cols_;
    requirement_.min_y = rows_;
  }
  void Render(ftxui::Screen& screen) override {
    for (int y = 0; y < rows_ && box_.y_min + y <= box_.y_max; ++y) {
      for (int x = 0; x < cols_ && box_.x_min + x <= box_.x_max; ++x) {
        const GridCell& cell = cells_[static_cast<std::size_t>(y * cols_ + x)];
        ftxui::Pixel& pixel = screen.PixelAt(box_.x_min + x, box_.y_min + y);
        pixel.character = cell.glyph;
        pixel.foreground_color = cell.fg;
        pixel.background_color = cell.bg;
        pixel.bold = cell.bold;
        pixel.dim = cell.dim;
        pixel.inverted = cell.inverted;
        pixel.underlined = cell.underlined;
      }
    }
  }

 private:
  int cols_, rows_;
  std::vector<GridCell> cells_;
};
}  // namespace

bool colorless() { return ftxui::Terminal::ColorSupport() == ftxui::Terminal::Color::Palette1; }

void GridCell::tone(core::Tone tone) {
  fg = tone_color(tone);
  dim = tone == core::Tone::Dim;
  bold = tone == core::Tone::Error || tone == core::Tone::Accent;
}

CellGrid::CellGrid(int cols, int rows)
    : cols_(std::max(1, cols)), rows_(std::max(1, rows)), cells_(static_cast<std::size_t>(cols_) * static_cast<std::size_t>(rows_)) {}

GridCell* CellGrid::at(int col, int row) {
  if (col < 0 || row < 0 || col >= cols_ || row >= rows_) return nullptr;
  return &cells_[static_cast<std::size_t>(row * cols_ + col)];
}

int CellGrid::text(int col, int row, std::string_view text, core::Tone tone, bool bold) {
  for (const auto& glyph : ftxui::Utf8ToGlyphs(std::string(text))) {
    if (glyph.empty()) continue;  // 두 칸 글자의 뒤 칸
    const int width = std::max(1, ftxui::string_width(glyph));
    GridCell* cell = at(col, row);
    if (cell == nullptr || at(col + width - 1, row) == nullptr) return col;
    cell->glyph = glyph;
    cell->tone(tone);
    cell->bold = cell->bold || bold;
    for (int extra = 1; extra < width; ++extra) at(col + extra, row)->glyph.clear();
    col += width;
  }
  return col;
}

ftxui::Element CellGrid::element(int row) const {
  if (row < 0 || row >= rows_) return std::make_shared<GridNode>(cols_, rows_, cells_);
  const auto from = cells_.begin() + static_cast<std::ptrdiff_t>(row) * cols_;
  return std::make_shared<GridNode>(cols_, 1, std::vector<GridCell>(from, from + cols_));
}

}  // namespace srf_viz::tui
