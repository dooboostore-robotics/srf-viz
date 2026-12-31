#pragma once

#include <QColor>

#include <memory>

#include "scene/app_layer.hpp"
#include "srf_engine/msgs.hpp"

namespace srf_viz::qt::scene {

// The plan or the local plan: a line, and every half a metre which way to look there
class PathLayer final : public AppLayer {
 public:
  using Path = std::shared_ptr<const srf_engine::msgs::Path> (VizModel::*)() const;
  PathLayer(std::string key, Path path, const QColor& color, VizModel& model, const SceneDisplays& displays);

 private:
  void draw(const SceneBrush& brush, const std::string& app) override;

  const Path path_;
  const QColor color_;
};

}  // namespace srf_viz::qt::scene
