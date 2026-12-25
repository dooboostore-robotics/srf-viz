#pragma once

#include <string>
#include <vector>

#include "srf_viz/qt/viz_plugin.hpp"

namespace srf_viz::qt {

// Registers only the core plugins named in ids (diagnostics, apps); an empty list registers nothing.
// Navigation panels (slam, navigation) come from srf-nav's viz/qt, saved maps (maps) from srf-map's, the arm panel (manipulator) from srf-manipulation's,
// machine resources (resources) from srf-system-agent's, driving (teleop) from srf-teleop's.
void register_qt_plugins(VizPluginRegistry& registry, const std::vector<std::string>& ids);

}  // namespace srf_viz::qt
