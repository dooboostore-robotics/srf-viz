#include "srf_viz/core/models/diagnostics/diagnostics_model.hpp"

#include "srf_viz/core/robots.hpp"
#include "srf_viz/core/store.hpp"

namespace srf_viz::core {

namespace msgs = srf_engine::msgs;

DiagnosticsModel::DiagnosticsModel(Store& store, Robots& apps)
    : apps_(apps),
      raw_(store.topic<msgs::DiagnosticArray>(srf_engine::DIAGNOSTICS_TOPIC_NAME, srf_engine::QOS_DIAGNOSTICS)),
      aggregated_(store.topic<msgs::DiagnosticArray>(srf_engine::DIAGNOSTICS_AGG_TOPIC_NAME)),
      toplevel_(store.topic<msgs::DiagnosticStatus>(srf_engine::DIAGNOSTICS_TOPLEVEL_STATE_TOPIC_NAME)),
      raw_changed_(raw_.slot().changed.connect([this] { collect(); })),
      aggregated_changed_(aggregated_.slot().changed.connect([this] { collect(); })),
      toplevel_changed_(toplevel_.slot().changed.connect([this] { collect(); })),
      apps_changed_(apps.changed.connect([this] { changed.emit(); })) {}

void DiagnosticsModel::collect() {
  const auto now = Clock::now();
  for (const auto& letter : raw_.drain()) by_app_[letter.origin].add_raw(*letter.message, now);
  for (const auto& letter : aggregated_.drain()) by_app_[letter.origin].set_aggregated(*letter.message, now);
  for (const auto& letter : toplevel_.drain()) by_app_[letter.origin].set_toplevel(*letter.message, now);
  changed.emit();
}

bool DiagnosticsModel::shown(const std::string& app) const {
  const std::string focus = apps_.focus();
  return focus.empty() || app.empty() || app == focus;
}

std::vector<DiagnosticsGroup> DiagnosticsModel::groups(Clock::time_point now) const {
  std::vector<DiagnosticsGroup> out;
  for (const auto& [app, diagnostics] : by_app_) {  // map: "" 이 맨 앞
    if (!shown(app)) continue;
    DiagnosticsGroup group{app, apps_.label(app), diagnostics.source(now).label(), diagnostics.toplevel(now),
                           diagnostics.rows(app, now)};
    if (group.rows.empty() && !group.toplevel) continue;
    out.push_back(std::move(group));
  }
  return out;
}

DiagnosticsSummary DiagnosticsModel::summary(Clock::time_point now) const {
  DiagnosticsSummary s;
  for (const auto& group : groups(now)) {
    for (const auto& row : group.rows) {
      if (row.group) continue;
      ++s.total;
      if (row.level == DiagnosticsRow::kWarn) ++s.warn;
      if (row.level >= DiagnosticsRow::kError) ++s.error;
    }
  }
  return s;
}

}  // namespace srf_viz::core
