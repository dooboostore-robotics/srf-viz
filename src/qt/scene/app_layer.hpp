#pragma once

#include <string>
#include <utility>

#include "scene/scene_displays.hpp"
#include "scene/scene_frames.hpp"
#include "scene/scene_layer.hpp"

namespace srf_viz::qt::scene {

// A display (its key: "scan", "plan" …) that is drawn of every App, before the next display begins: no map lies over the robot of another App
class AppLayer : public SceneLayer {
 public:
  AppLayer(std::string key, VizModel& model, const SceneDisplays& displays) : key_(std::move(key)), model_(model), displays_(displays), frames_(model) {}
  void paint(const SceneBrush& brush, const Apps& apps) override;

 protected:
  virtual void draw(const SceneBrush& brush, const std::string& app) = 0;  // inside the AppScope of this App
  [[nodiscard]] virtual bool draws() const { return displays_.draws(key_); }

  const std::string key_;
  VizModel& model_;
  const SceneDisplays& displays_;
  const SceneFrames frames_;
};

}  // namespace srf_viz::qt::scene
