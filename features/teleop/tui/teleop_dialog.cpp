#include "features/teleop/tui/teleop_dialog.hpp"

#include <cmath>
#include <cstdio>
#include <utility>

#include "srf_viz/tui/views/figure_view.hpp"

namespace srf_viz::features {

using namespace ftxui;

namespace {
// 최대 속도 중 얼마나 (방향은 값의 부호)
tui::Line meter(const std::string& label, double value, double limit, const char* unit) {
  char text_value[32];
  std::snprintf(text_value, sizeof(text_value), "%+.2f %s", value, unit);
  return {.text = label, .figure = core::Progress{limit > 0 ? std::abs(value) / limit : 0.0}, .value = text_value};
}
}  // namespace

TeleopDialog::TeleopDialog(std::shared_ptr<core::TeleopModel> model, std::shared_ptr<core::TeleopChannel> channel,
                           std::function<void()> pick_targets)
    : Dialog(model_), model_(std::move(model), std::move(channel), std::move(pick_targets)) {}

std::vector<Element> TeleopDialog::content(int width) {
  const auto& teleop = model_.teleop();
  const core::TeleopCommand c = teleop.command();
  const auto& profile = teleop.profile();
  const auto& limits = profile.limits();
  std::vector<Element> rows;
  Element route = paragraph(model_.channel().route_text());
  rows.push_back(route);
  rows.push_back(separatorLight());
  tui::Lines meters = {meter("앞뒤", c.linear, limits.max_linear, "m/s"), meter("회전", c.angular, limits.max_angular, "rad/s")};
  if (profile.uses_side_and_up()) {
    meters.push_back(meter("옆", c.lateral, limits.max_linear, "m/s"));
    meters.push_back(meter("위아래", c.vertical, limits.max_linear, "m/s"));
  }
  const tui::LineColumns columns(meters);
  for (const auto& line : meters) rows.push_back(columns.render(line, width));
  rows.push_back(separatorLight());
  rows.push_back(text(model_.key_status()));
  return rows;
}

}  // namespace srf_viz::features
