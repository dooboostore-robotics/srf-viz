#include "srf_viz/tui/dialog/targets_dialog.hpp"

#include "srf_viz/core/i18n.hpp"
#include "srf_viz/tui/style.hpp"

namespace srf_viz::tui {

using namespace ftxui;
using EStop = core::EStopModel::EStop;

std::vector<Element> TargetsDialog::content(int) {
  const Color red = Color::RGB(229, 72, 77), amber = Color::RGB(224, 160, 48);
  // Filled = it is on. dim: there is nothing to press
  const auto button = [](const std::string& label, Color tone, bool on = false) {
    const Element text_of = text(" " + label + " ") | bold;
    return on ? text_of | color(Color::Black) | bgcolor(tone) : text_of | color(tone);
  };
  std::vector<Element> rows;
  for (const auto& line : model_.draw()) {
    const auto& stop = line.e_stop;
    Element name = text(std::string(line.current ? "❯ " : "  ") + line.text);
    Elements row{line.current ? name | inverted | color(Color::Cyan) : name, text("  "), paragraph(stop.text) | tone_style(stop.tone) | flex};
    if (stop.reset != 0) row.push_back(text(std::string(" [r ") + tr("srf-viz.e_stop.reset") + "]") | bold);
    row.push_back(text("  "));
    if (stop.ids.empty() && stop.text.empty()) {
      row.push_back(text(std::string(" ") + tr("srf-viz.e_stop.not_here")) | dim | size(WIDTH, EQUAL, 23));
    } else {
      row.push_back((stop.ids.empty() ? text(" p E-PAUSE") | dim : button("p E-PAUSE", amber, stop.on == EStop::HoldTorque)) | size(WIDTH, EQUAL, 12));
      row.push_back((stop.ids.empty() ? text(" e E-STOP") | dim : button("e E-STOP", red, stop.on == EStop::ReleaseTorque)) | size(WIDTH, EQUAL, 11));
    }
    rows.push_back(hbox(std::move(row)));
  }
  rows.push_back(separatorEmpty());
  rows.push_back(hbox({filler(), button(std::string("P ") + tr("srf-viz.e_pause.all"), amber), text(" "), button(std::string("! ") + tr("srf-viz.e_stop.all"), red)}));
  return rows;
}

}  // namespace srf_viz::tui
