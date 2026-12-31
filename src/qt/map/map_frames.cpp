#include "map/map_frames.hpp"

#include "srf_tf/buffer.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt::map {

std::optional<srf_engine::msgs::Transform> MapFrames::frame(const std::string& name) const {
  try {
    return model_.tf_buffer().lookup_transform("map", name).transform;
  } catch (const srf_tf::TransformException&) {
    return std::nullopt;
  }
}

std::optional<srf_engine::msgs::Transform> MapFrames::robot() const {
  const auto on_the_floor = frame("base_footprint");
  return on_the_floor ? on_the_floor : frame("base_link");
}

}  // namespace srf_viz::qt::map
