#pragma once

#include <optional>
#include <string>

#include "srf_engine/msgs.hpp"

namespace srf_viz::qt {
class VizModel;
}

namespace srf_viz::qt::scene {

// Where things stand in the fixed frame, of the App of the AppScope (else the reference)
class SceneFrames {
 public:
  explicit SceneFrames(const VizModel& model) : model_(model) {}

  [[nodiscard]] std::optional<srf_engine::msgs::Transform> frame(const std::string& name) const;  // as TF knows it
  [[nodiscard]] std::optional<srf_engine::msgs::Transform> map() const;                           // known without TF when it is the fixed frame
  [[nodiscard]] std::optional<srf_engine::msgs::Transform> corner(const srf_engine::msgs::OccupancyGrid& grid) const;  // the first cell
  [[nodiscard]] std::optional<srf_engine::msgs::Transform> robot() const;                         // on the floor, from TF or else from its odometry
  [[nodiscard]] std::optional<srf_engine::msgs::Vector3> body() const;                            // the same at the height of base_link (a drone)

 private:
  [[nodiscard]] std::optional<srf_engine::msgs::Transform> fixed_or(const std::string& name) const;

  const VizModel& model_;
};

}  // namespace srf_viz::qt::scene
