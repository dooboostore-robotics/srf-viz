#include "srf_viz/tui/testing/tui_driver.hpp"

#include <ftxui/dom/node.hpp>
#include <ftxui/screen/screen.hpp>
#include <ftxui/screen/string.hpp>

#include "srf_viz/tui/app.hpp"

namespace srf_viz::tui {

TuiDriver& TuiDriver::press(const std::string& key) {
  app_.window().on_key(core::Key(key));
  return *this;
}

TuiDriver& TuiDriver::open_tab(const std::string& id) {
  app_.window().open_tab(id);
  app_.window().tick();
  return *this;
}

TuiDriver& TuiDriver::type(std::string_view text) {
  for (const auto& glyph : ftxui::Utf8ToGlyphs(std::string(text))) press(glyph == " " ? std::string("space") : glyph);
  return *this;
}

const std::string& TuiDriver::draw() {
  app_.tick();
  auto element = app_.window().render(width_, height_);
  auto screen = ftxui::Screen(width_, height_);
  ftxui::Render(screen, element);
  screen_.clear();
  for (int y = 0; y < height_; ++y) {
    std::string row;
    for (int x = 0; x < width_; ++x) row += screen.PixelAt(x, y).character;
    while (!row.empty() && row.back() == ' ') row.pop_back();
    screen_ += row + "\n";
  }
  return screen_;
}

bool TuiDriver::shows(std::string_view text) {
  draw();
  return screen_.find(text) != std::string::npos;
}

}  // namespace srf_viz::tui
