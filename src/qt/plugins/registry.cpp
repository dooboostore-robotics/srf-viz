#include "srf_viz/qt/plugins/registry.hpp"

#include <memory>

#include "apps_qt_plugin.hpp"         // plugins/apps/qt
#include "diagnostics_qt_plugin.hpp"  // plugins/diagnostics/qt

namespace srf_viz::qt {

void register_qt_plugins(VizPluginRegistry& registry, const std::vector<std::string>& ids) {
  for (const auto& id : ids) {
    if (id == "diagnostics") {
      registry.add(id, [] { return std::make_unique<DiagnosticsPlugin>(); });
    } else if (id == "apps") {
      registry.add(id, [] { return std::make_unique<AppsPlugin>(); });
    }
  }
}

}  // namespace srf_viz::qt
