#include "srf_viz/tui/plugins/default_tui_plugins.hpp"

#include <memory>

#include "tui/plugins/apps/apps_plugin.hpp"
#include "tui/plugins/diagnostics/diagnostics_plugin.hpp"
#include "tui/plugins/log/log_plugin.hpp"
#include "tui/plugins/map/map_plugin.hpp"
#include "tui/plugins/topics/topics_plugin.hpp"

namespace srf_viz::features {

void DefaultTuiPlugins::add_to(tui::PluginRegistry& registry) {
  registry.add("map", [] { return std::make_unique<MapTuiPlugin>(); });
  registry.add("topics", [] { return std::make_unique<TopicsTuiPlugin>(); });
  registry.add("log", [] { return std::make_unique<LogTuiPlugin>(); });
  registry.add("diagnostics", [] { return std::make_unique<DiagnosticsTuiPlugin>(); });
  registry.add("apps", [] { return std::make_unique<AppsTuiPlugin>(); });
}

}  // namespace srf_viz::features
