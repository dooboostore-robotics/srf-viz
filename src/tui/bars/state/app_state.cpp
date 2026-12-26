#include "srf_viz/tui/bars/state/app_state.hpp"

#include "srf_viz/core/robots.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

// "대상 ★ 이름#id +N" (Enter = 대상 고르기 창)
std::string AppState::text() const {
  const std::string text = apps_.targets_text();
  return text.empty() ? std::string(tr("srf-viz.robot_state.no_app")) : i18n::text("srf-viz.robot_state.targets", text.c_str());
}

core::Tone AppState::tone() const { return apps_.names().empty() ? core::Tone::Dim : core::Tone::Accent; }

bool AppState::focusable() const { return activate_ && !apps_.names().empty(); }

}  // namespace srf_viz::tui
