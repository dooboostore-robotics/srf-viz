#pragma once

#include <QMatrix4x4>

#include <functional>

#include "drawing/plugin_drawings.hpp"
#include "scene/scene_frames.hpp"
#include "scene/scene_layer.hpp"

class QPainter;

namespace srf_viz::qt::scene {

// What plugins draw on the floor: over the map, under the paths and the robot
class UnderlayLayer final : public SceneLayer {
 public:
  using Underlay = std::function<void(QPainter& painter, const QMatrix4x4& map_to_clip)>;
  explicit UnderlayLayer(const VizModel& model) : frames_(model) {}
  void paint(const SceneBrush& brush, const Apps& apps) override;

  drawing::PluginDrawings<Underlay> drawings;

 private:
  const SceneFrames frames_;
};

}  // namespace srf_viz::qt::scene
