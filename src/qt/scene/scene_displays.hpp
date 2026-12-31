#pragma once

#include <functional>
#include <set>
#include <string>
#include <utility>

namespace srf_viz::qt::scene {

// Which displays of the 3D scene are switched on, and of which App each of them is drawn
class SceneDisplays {
 public:
  void set(const std::string& key, bool on) { on ? (void)on_.insert(key) : (void)on_.erase(key); }
  [[nodiscard]] bool on(const std::string& key) const { return on_.contains(key); }
  [[nodiscard]] bool draws(const std::string& key) const { return on(key) && (!app_draws_ || app_draws_(key)); }  // of the App of the AppScope (else the reference)

  void set_app_draws(std::function<bool(const std::string& key)> draws) { app_draws_ = std::move(draws); }
  [[nodiscard]] bool of_several_apps() const { return static_cast<bool>(app_draws_); }  // the view of a plugin (an arm) is about the reference

  void set_point_scale(double scale) { point_scale_ = scale; }
  [[nodiscard]] double point_scale() const { return point_scale_; }  // how big the points of clouds are, 1 = as they are

 private:
  // off: the costmaps · collision · joint_axes until chosen, logs · status (the text over the picture) and frame_names because the web has none
  std::set<std::string> on_{"grid", "tf", "model", "scan", "imu", "odom", "filtered", "map", "plan", "local_plan", "trail", "axes"};
  std::function<bool(const std::string&)> app_draws_;
  double point_scale_ = 1.0;
};

}  // namespace srf_viz::qt::scene
