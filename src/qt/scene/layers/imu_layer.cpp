#include "scene/layers/imu_layer.hpp"

#include "scene/scene_brush.hpp"
#include "scene/vectors.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt::scene {

void ImuLayer::draw(const SceneBrush& brush, const std::string&) {
  const auto imu = model_.imu();
  const auto frame = imu ? frames_.frame(imu->header.frame_id) : std::nullopt;
  if (frame) brush.draw_yaw_arrow(vector_of(frame->translation), imu->orientation, 0.3, QColor(230, 90, 230, 230));
}

}  // namespace srf_viz::qt::scene
