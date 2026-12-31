#pragma once

#include <QVector3D>

#include <map>
#include <string>
#include <vector>

#include "scene/app_layer.hpp"

namespace srf_viz::qt::scene {

// Where each App went, by its filtered odometry
class TrailLayer final : public AppLayer {
 public:
  TrailLayer(VizModel& model, const SceneDisplays& displays) : AppLayer("trail", model, displays) {}
  void clear();
  void keep_only(const Apps& apps) override;

 private:
  void draw(const SceneBrush& brush, const std::string& app) override;

  std::map<std::string, std::vector<QVector3D>> trails_;  // of every App
};

}  // namespace srf_viz::qt::scene
