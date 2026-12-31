#pragma once

#include <QPointF>

#include <functional>
#include <optional>

#include "drawing/plugin_drawings.hpp"
#include "scene/scene_frames.hpp"
#include "scene/scene_layer.hpp"

class QPainter;

namespace srf_viz::qt::scene {

// What plugins draw over the scene, and the names of the Apps over all of that
class OverlayLayer final : public SceneLayer {
 public:
  using Overlay = std::function<void(QPainter& painter, const std::function<std::optional<QPointF>(double, double, double)>& at)>;
  explicit OverlayLayer(const VizModel& model) : frames_(model) {}
  void paint(const SceneBrush& brush, const Apps& apps) override;

  drawing::PluginDrawings<Overlay> drawings;
  Overlay names;

 private:
  const SceneFrames frames_;
};

}  // namespace srf_viz::qt::scene
