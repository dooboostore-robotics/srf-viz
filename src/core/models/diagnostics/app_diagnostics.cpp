#include "srf_viz/core/models/diagnostics/app_diagnostics.hpp"

namespace srf_viz::core {

const DiagnosticsSource& AppDiagnostics::source(Clock::time_point now) const {
  if (aggregated_.fresh(now)) return aggregated_;
  return raw_;
}

std::optional<int> AppDiagnostics::toplevel(Clock::time_point now) const {
  if (!toplevel_ || now - toplevel_at_ >= kToplevelFresh) return std::nullopt;
  return toplevel_->level;
}

}  // namespace srf_viz::core
