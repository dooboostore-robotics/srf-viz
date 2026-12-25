#include "srf_viz/core/presentation/pages/main_menu_model.hpp"

#include <string>
#include <utility>

#include "srf_engine/context.hpp"
#include "srf_viz/core/models/apps/apps_format.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

MainMenuModel::MainMenuModel(srf_engine::Context& context, Robots& robots)
    : context_(context), robots_(robots), on_robots_(robots.changed.connect([this] { changed_ = true; })) {}

bool MainMenuModel::take_changed() { return std::exchange(changed_, false); }

std::string MainMenuModel::robot_label(const std::string& name) const {
  for (const auto& row : robots_.rows()) {
    if (row.name != name) continue;
    std::string out = std::string(row.targeted ? "☑ " : "☐ ") + (row.reference ? "★ " : "  ") + (row.live ? "● " : "○ ") + row.label;
    return out + " · " + (row.age_sec ? AppsFormat::age(*row.age_sec) : std::string(robots_.connected(name) ? tr("srf-viz.common.connected") : tr("srf-viz.common.not_heard")));
  }
  return robots_.label(name);
}

std::vector<MenuEntry> MainMenuModel::entries() {
  const auto names = robots_.names();
  if (names.empty()) {
    const bool local = context_.peer_network() == nullptr;
    return {{.key = "", .label = [local] { return std::string(local ? tr("srf-viz.main_menu_model.no_robot_this_app_only") : tr("srf-viz.main_menu_model.no_robot_waiting")); }, .action = {}}};
  }
  std::vector<MenuEntry> out;
  for (const auto& name : names) {
    out.push_back({.key = "", .label = [this, name] { return robot_label(name); }, .action = [this, name] { robots_.set_focus(name); }});
  }
  return out;
}

Lines MainMenuModel::center_lines(const Lines& summary) const {
  Lines lines = {{tr("srf-viz.main_menu_model.summary"), Tone::Accent, true}};
  lines.insert(lines.end(), summary.begin(), summary.end());
  lines.push_back({""});
  lines.push_back({tr("srf-viz.main_menu_model.enter_reference_t_targets_letter"), Tone::Dim});
  return lines;
}

}  // namespace srf_viz::core
