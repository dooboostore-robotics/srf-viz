#pragma once
// 기본 기능: 지도. 기본 겹침 (MapLayerSet) 을 App 의 지도에 넣고, 오른쪽 탭 · 경로 "map" 으로 MapPage, 왼쪽 칸에 Displays 묶음.
#include <utility>

#include "srf_viz/core/models/map/map_layer_set.hpp"
#include "srf_viz/tui/plugin.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::features {

class MapTuiPlugin final : public tui::Plugin {
 public:
  explicit MapTuiPlugin(core::MapLayerOptions options = {}) : layers_(std::move(options)) {}
  [[nodiscard]] tui::PluginInfo info() const override { return {"map", tr("srf-viz.common.map")}; }
  void install(tui::App& app) override;

 private:
  core::MapLayerSet layers_;
};

}  // namespace srf_viz::features
