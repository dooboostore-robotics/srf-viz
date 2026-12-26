#include "srf_viz/core/models/diagnostics/aggregated_diagnostics.hpp"

namespace srf_viz::core {

std::vector<DiagnosticsRow> AggregatedDiagnostics::rows(const std::string& app, Clock::time_point now) const {
  std::vector<DiagnosticsRow> out;
  if (!fresh(now)) return out;
  std::string group;
  std::size_t group_row = 0;
  for (const auto& s : array_->status) {
    const bool child = !group.empty() && s.name.rfind(group + "/", 0) == 0;
    if (child) {
      out[group_row].group = true;
      out.push_back({app, 1, false, s.name, s.name.substr(group.size() + 1), s.level, s.message, s.hardware_id, s.values});
    } else {
      group = s.name;
      group_row = out.size();
      const std::string shown = !s.name.empty() && s.name.front() == '/' ? s.name.substr(1) : s.name;
      out.push_back({app, 0, false, s.name, shown, s.level, s.message, s.hardware_id, s.values});
    }
  }
  return out;
}

}  // namespace srf_viz::core
