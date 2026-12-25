#include "srf_viz/tui/views/panel.hpp"

#include <algorithm>
#include <cmath>

#include <ftxui/dom/node.hpp>
#include <ftxui/screen/string.hpp>

#include "srf_viz/tui/painter/cell_grid.hpp"

namespace srf_viz::tui {

namespace {
class PanelNode final : public ftxui::Node {
 public:
  PanelNode(PanelLook look, ftxui::Element body) : Node({std::move(body)}), look_(std::move(look)) {}

  void ComputeRequirement() override {
    children_[0]->ComputeRequirement();
    requirement_ = children_[0]->requirement();
    requirement_.min_x += 2;
    requirement_.min_y += 2;
  }
  void SetBox(ftxui::Box box) override {
    Node::SetBox(box);
    children_[0]->SetBox({box.x_min + 1, box.x_max - 1, box.y_min + 1, box.y_max - 1});
  }
  void Render(ftxui::Screen& screen) override {
    children_[0]->Render(screen);
    const int width = box_.x_max - box_.x_min + 1, height = box_.y_max - box_.y_min + 1;
    if (width < 2 || height < 2) return;
    const core::Tone tone = look_.focused ? core::Tone::Accent : look_.tone;
    const int around = 2 * (width + height) - 4;
    const int done = look_.progress && !std::isnan(*look_.progress) ? static_cast<int>(std::floor(std::clamp(*look_.progress, 0.0, 1.0) * around)) : 0;
    for (int i = 0; i < around; ++i) {
      const auto [x, y, glyph] = edge(i, width, height, i < done);
      put(screen, x, y, glyph, i < done ? core::Tone::Accent : tone);
    }
    int right = width - 2;  // 덧글이 먼저 자리를 갖고 (숫자), 제목이 남은 자리에서 잘린다
    if (!look_.note.empty() && ftxui::string_width(look_.note) + 4 <= width) {
      right -= ftxui::string_width(look_.note) + 2;
      write(screen, right, " " + look_.note + " ", look_.tone, false, width - 1);
    }
    if (!look_.title.empty()) write(screen, 2, " " + look_.title + " ", look_.focused ? core::Tone::Accent : core::Tone::Normal, look_.focused, right);
  }

 private:
  struct Edge {
    int x, y;
    const char* glyph;
  };
  static Edge edge(int i, int w, int h, bool thick) {
    const char *across = thick ? "━" : "─", *down = thick ? "┃" : "│";
    if (i < w) return {i, 0, i == 0 ? "╭" : i == w - 1 ? "╮" : across};
    i -= w;
    if (i < h - 2) return {w - 1, i + 1, down};
    i -= h - 2;
    if (i < w) return {w - 1 - i, h - 1, i == 0 ? "╯" : i == w - 1 ? "╰" : across};
    return {0, h - 2 - (i - w), down};
  }
  void put(ftxui::Screen& screen, int x, int y, const std::string& glyph, core::Tone tone, bool bold = false, bool inverted = false) const {
    GridCell look;
    look.tone(tone);
    ftxui::Pixel& pixel = screen.PixelAt(box_.x_min + x, box_.y_min + y);
    pixel.character = glyph;
    pixel.foreground_color = look.fg;
    pixel.dim = look.dim;
    pixel.bold = look.bold || bold;
    pixel.inverted = inverted;
  }
  // 윗변의 글. end 앞에서 멈춘다
  void write(ftxui::Screen& screen, int x, const std::string& text, core::Tone tone, bool inverted, int end) const {
    for (const auto& glyph : ftxui::Utf8ToGlyphs(text)) {
      if (glyph.empty()) continue;
      const int cells = std::max(1, ftxui::string_width(glyph));
      if (x + cells > end) return;
      put(screen, x, 0, glyph, tone, !inverted && tone == core::Tone::Normal, inverted);
      for (int extra = 1; extra < cells; ++extra) put(screen, x + extra, 0, "", tone, false, inverted);
      x += cells;
    }
  }

  PanelLook look_;
};
}  // namespace

ftxui::Element panel(PanelLook look, ftxui::Element body) { return std::make_shared<PanelNode>(std::move(look), std::move(body)); }

}  // namespace srf_viz::tui
