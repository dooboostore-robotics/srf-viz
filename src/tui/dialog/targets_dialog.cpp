#include "srf_viz/tui/dialog/targets_dialog.hpp"

#include "srf_viz/core/i18n.hpp"
#include "srf_viz/tui/style.hpp"

namespace srf_viz::tui {

using namespace ftxui;

std::vector<Element> TargetsDialog::content(int) {
  const auto button = [](const std::string& label) { return text(" " + label + " ") | bold | color(Color::White) | bgcolor(Color::Red); };
  std::vector<Element> rows;
  for (const auto& line : model_.draw()) {
    Element name = text(std::string(line.current ? "❯ " : "  ") + line.text);
    Elements row{line.current ? name | inverted | color(Color::Cyan) : name, text("  "), text(line.e_stop.text) | tone_style(line.e_stop.tone) | flex_shrink, filler()};
    if (line.e_stop.reset != 0) row.push_back(text(std::string(" [r ") + tr("srf-viz.e_stop.reset") + "]") | bold);
    row.push_back(text("  "));
    row.push_back((line.e_stop.ids.empty() ? text(std::string(" ") + (line.e_stop.text.empty() ? tr("srf-viz.e_stop.not_here") : "E-STOP")) | dim : button("e E-STOP")) | size(WIDTH, EQUAL, 12));
    rows.push_back(hbox(std::move(row)));
  }
  rows.push_back(separatorEmpty());
  rows.push_back(hbox({filler(), button(std::string("! ") + tr("srf-viz.e_stop.all"))}));
  return rows;
}

}  // namespace srf_viz::tui
