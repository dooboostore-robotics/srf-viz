#pragma once

#include <string>
#include <utility>

#include "srf_viz/qt/app_scope.hpp"

namespace srf_viz::qt {
class VizModel;
}

namespace srf_viz::qt::drawing {

// A display (its key: "scan", "plan" …) that is drawn of every App, before the next display begins: no map lies over the robot of another App.
// Of a view with these layers, displays and frames (scene::AppLayer, map::AppLayer)
template <class Layer, class Displays, class Frames>
class AppLayer : public Layer {
 public:
  using typename Layer::Apps;
  using typename Layer::Brush;

  AppLayer(std::string key, VizModel& model, const Displays& displays) : key_(std::move(key)), model_(model), displays_(displays), frames_(model) {}
  void paint(const Brush& brush, const Apps& apps) override {
    for (const auto& app : apps) {
      const AppScope scope(app);
      if (draws()) draw(brush, app);
    }
  }

 protected:
  virtual void draw(const Brush& brush, const std::string& app) = 0;  // inside the AppScope of this App
  [[nodiscard]] virtual bool draws() const { return displays_.draws(key_); }

  const std::string key_;
  VizModel& model_;
  const Displays& displays_;
  const Frames frames_;
};

}  // namespace srf_viz::qt::drawing
