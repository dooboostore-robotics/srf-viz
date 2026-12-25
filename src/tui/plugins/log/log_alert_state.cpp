#include "tui/plugins/log/log_alert_state.hpp"

#include "srf_viz/core/models/log/log_model.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::features {

std::string LogAlertState::text() const {
  const auto total = model_.unseen_total();
  if (total.errors == 0 && total.warnings == 0) return {};
  std::string out;
  if (total.errors > 0) out = "✗ " + i18n::text("srf-viz.log_alert_state.errors", static_cast<int>(total.errors));
  if (total.warnings > 0) out += std::string(out.empty() ? "" : " · ") + "⚠ " + i18n::text("srf-viz.common.warnings", static_cast<int>(total.warnings));
  std::string who;
  for (const auto& [robot, tally] : model_.unseen()) {
    if (robot.empty()) continue;  // 이 App 은 이름을 붙이지 않는다
    who += (who.empty() ? "" : ", ") + robots_.label(robot);
  }
  return who.empty() ? out : out + " (" + who + ")";
}

core::Tone LogAlertState::tone() const { return model_.unseen_total().errors > 0 ? core::Tone::Error : core::Tone::Warn; }

}  // namespace srf_viz::features
