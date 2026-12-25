#include "srf_viz/tui/bars/state/robot_state.hpp"

#include "srf_viz/core/robots.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

// "대상 ★ 이름#id +N" (Enter = 대상 고르기 창)
std::string RobotState::text() const {
  const std::string text = robots_.targets_text();
  return text.empty() ? std::string(tr("srf-viz.robot_state.no_app")) : i18n::text("srf-viz.robot_state.targets", text.c_str());
}

core::Tone RobotState::tone() const { return robots_.names().empty() ? core::Tone::Dim : core::Tone::Accent; }

bool RobotState::focusable() const { return activate_ && !robots_.names().empty(); }

}  // namespace srf_viz::tui
