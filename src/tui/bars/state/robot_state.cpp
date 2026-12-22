#include "srf_viz/tui/bars/state/robot_state.hpp"

#include "srf_viz/core/robots.hpp"

namespace srf_viz::tui {

// "대상 ★ 이름#id +N" (Enter = 대상 고르기 창)
std::string RobotState::text() const {
  const std::string text = robots_.targets_text();
  return text.empty() ? std::string("App 없음") : "대상 " + text;
}

core::Tone RobotState::tone() const { return robots_.names().empty() ? core::Tone::Dim : core::Tone::Accent; }

bool RobotState::focusable() const { return activate_ && !robots_.names().empty(); }

}  // namespace srf_viz::tui
