#include "scene/scene_frames.hpp"

#include "scene/vectors.hpp"
#include "srf_engine/math.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt::scene {

using srf_engine::msgs::Transform;

std::optional<Transform> SceneFrames::frame(const std::string& name) const {
  const auto at = model_.transform_in_fixed(name);
  return at ? std::optional(at->transform) : std::nullopt;
}

std::optional<Transform> SceneFrames::fixed_or(const std::string& name) const { return name == model_.fixed_frame() ? srf_engine::math::kIdentity : frame(name); }

std::optional<Transform> SceneFrames::map() const { return fixed_or("map"); }

std::optional<Transform> SceneFrames::corner(const srf_engine::msgs::OccupancyGrid& grid) const {
  const auto at = fixed_or(grid.header.frame_id);
  if (!at) return std::nullopt;
  const auto& origin = grid.info.origin;
  return srf_engine::math::compose(*at, Transform{{origin.position.x, origin.position.y, 0.0}, origin.orientation});
}

std::optional<Transform> SceneFrames::robot() const {
  for (const char* name : {"base_footprint", "base_link"})
    if (const auto at = model_.pose_in_fixed(name)) return transform_of(at->pose);
  const auto filtered = model_.filtered();
  const auto at = filtered ? frame(filtered->header.frame_id) : std::nullopt;
  return at ? std::optional(srf_engine::math::compose(*at, transform_of(filtered->pose.pose))) : std::nullopt;
}

std::optional<srf_engine::msgs::Vector3> SceneFrames::body() const {
  auto at = robot();
  if (!at) return std::nullopt;
  if (const auto link = model_.pose_in_fixed("base_link")) at->translation.z = link->pose.position.z;
  return at->translation;
}

}  // namespace srf_viz::qt::scene
