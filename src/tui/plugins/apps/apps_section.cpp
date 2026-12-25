#include "tui/plugins/apps/apps_section.hpp"

#include "tui/plugins/apps/app_item.hpp"
#include "srf_viz/core/models/apps/apps_model.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/tui/window.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::features {

tui::Lines AppsSection::rows() {
  shown_ = model_.cards();
  tui::Lines out;
  for (const auto& c : shown_) out.push_back({app_row(c, robots_.targeted(c.app)), c.stale ? core::Tone::Dim : core::Tone::Normal});
  if (out.empty()) out.push_back({tr("srf-viz.common.nothing_on_srf_apps_yet"), core::Tone::Dim});
  return out;
}

void AppsSection::activate(std::size_t row) {
  if (row >= shown_.size()) return;
  window_.home();  // 오른쪽에 쌓인 화면 위가 아니라 새로 (b · m 으로 개요)
  open_app(shown_[row], robots_, window_, ui_);
}

}  // namespace srf_viz::features
