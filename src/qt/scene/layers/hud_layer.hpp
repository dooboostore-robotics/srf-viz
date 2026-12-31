#pragma once

#include <QElapsedTimer>

#include "scene/scene_frames.hpp"
#include "scene/scene_layer.hpp"

namespace srf_viz::qt::scene {

class SceneDisplays;

// The text at the top left ("status"): the fixed frame, pictures per second, where the robot is, the nearest thing it sees
class HudLayer final : public SceneLayer {
 public:
  HudLayer(const VizModel& model, const SceneDisplays& displays);
  void paint(const SceneBrush& brush, const Apps& apps) override;

 private:
  void count_picture();

  const VizModel& model_;
  const SceneDisplays& displays_;
  const SceneFrames frames_;
  QElapsedTimer clock_;
  int pictures_ = 0;
  double fps_ = 0.0;
};

}  // namespace srf_viz::qt::scene
