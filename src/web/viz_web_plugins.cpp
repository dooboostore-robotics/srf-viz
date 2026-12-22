#include "srf_viz/web/viz_web_plugins.hpp"

#include "apps_web_plugin.hpp"         // plugins/apps/web
#include "diagnostics_web_plugin.hpp"  // plugins/diagnostics/web
#include "teleop_drone_web_plugin.hpp"  // plugins/teleop_drone/web
#include "teleop_web_plugin.hpp"       // plugins/teleop/web
#include "srf_engine/util/json.hpp"

namespace srf_viz::web {

std::string manifest_json(const std::vector<std::unique_ptr<IVizWebPlugin>>& plugins) {
  srf_engine::Json list = srf_engine::Json::array();
  for (const auto& plugin : plugins) {
    const VizWebPluginInfo info = plugin->info();
    srf_engine::Json entry = srf_engine::Json::object();
    entry["name"] = info.name;
    entry["title"] = info.title;
    entry["module"] = info.module;
    if (!info.options.empty()) {
      srf_engine::Json options = srf_engine::Json::object();
      for (const auto& [name, value] : info.options) options[name] = value;
      entry["options"] = std::move(options);
    }
    list.push(std::move(entry));
  }
  return list.dump();
}

void register_web_plugins(VizWebPluginRegistry& registry,
                               const std::vector<std::string>& ids) {
  for (const auto& id : ids) {
    if (id == "teleop") {
      registry.add(id, [] { return std::make_unique<TeleopWebPlugin>(); });
    } else if (id == "teleop_drone") {
      registry.add(id, [] { return std::make_unique<TeleopDroneWebPlugin>(); });
    } else if (id == "diagnostics") {
      registry.add(id, [] { return std::make_unique<DiagnosticsWebPlugin>(); });
    } else if (id == "apps") {
      registry.add(id, [] { return std::make_unique<AppsWebPlugin>(); });
    }
  }
}

}  // namespace srf_viz::web
