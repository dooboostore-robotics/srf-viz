#include "tui/plugins/diagnostics/diag_state.hpp"

#include "srf_viz/core/models/diagnostics/diagnostics_model.hpp"
#include "srf_viz/tui/window.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::features {

std::string DiagState::text() const {
  const auto s = model_.summary();
  if (s.total == 0) return std::string(tr("srf-viz.common.diagnostics")) + " -";
  if (s.error > 0) return i18n::text("srf-viz.diag_state.diagnostics_errors", static_cast<int>(s.error)) + (s.warn > 0 ? " · " + i18n::text("srf-viz.common.warnings", static_cast<int>(s.warn)) : std::string());
  if (s.warn > 0) return i18n::text("srf-viz.diag_state.diagnostics_warnings", static_cast<int>(s.warn));
  return std::string(tr("srf-viz.common.diagnostics")) + " OK(" + std::to_string(s.total) + ")";
}

core::Tone DiagState::tone() const {
  const auto s = model_.summary();
  if (s.total == 0) return core::Tone::Dim;
  if (s.error > 0) return core::Tone::Error;
  return s.warn > 0 ? core::Tone::Warn : core::Tone::Good;
}

void DiagState::activate() { window_.navigate("diagnostics"); }

}  // namespace srf_viz::features
