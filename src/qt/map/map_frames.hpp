#pragma once

#include <optional>
#include <string>

#include "srf_engine/msgs.hpp"

namespace srf_viz::qt {
class VizModel;
}

namespace srf_viz::qt::map {

// Where things stand on the map, of the App of the AppScope (else the reference)
class MapFrames {
 public:
  explicit MapFrames(VizModel& model) : model_(model) {}

  [[nodiscard]] std::optional<srf_engine::msgs::Transform> frame(const std::string& name) const;  // as TF knows it
  [[nodiscard]] std::optional<srf_engine::msgs::Transform> robot() const;

 private:
  VizModel& model_;
};

}  // namespace srf_viz::qt::map
