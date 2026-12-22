#include "srf_viz/tui/dialog/dialog.hpp"

#include <algorithm>

#include "srf_viz/tui/style.hpp"

namespace srf_viz::tui {

using namespace ftxui;

std::vector<Element> Dialog::body_elements() const {
  std::vector<Element> out;
  for (const auto& line : model_.body()) out.push_back(paragraph(line));
  return out;
}

Element Dialog::render(const RenderContext& context) {
  const core::Tone tone = model_.frame_tone();
  const int width = std::clamp(model_.preferred_width(), 24, std::max(24, context.width - 4));
  Elements rows = {text(" " + model_.title() + " ") | bold | tone_style(tone), separatorLight()};
  for (auto& e : content(width - 4)) rows.push_back(std::move(e));
  if (const std::string foot = model_.footer(); !foot.empty()) {
    rows.push_back(separatorLight());
    rows.push_back(paragraph(foot) | dim);
  }
  return vbox(std::move(rows)) | size(WIDTH, EQUAL, width) | borderStyled(ROUNDED, tone_color(tone)) | clear_under | center;
}

}  // namespace srf_viz::tui
