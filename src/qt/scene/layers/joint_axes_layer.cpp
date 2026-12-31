#include "scene/layers/joint_axes_layer.hpp"

#include "scene/scene_brush.hpp"
#include "scene/vectors.hpp"
#include "srf_engine/math.hpp"
#include "srf_viz/qt/robot_model.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt::scene {

void JointAxesLayer::draw(const SceneBrush& brush, const std::string&) {
  const auto* robot = model_.robot_model().description();
  if (robot == nullptr) return;
  for (const auto& joint : robot->joints) {
    const auto frame = joint.movable() ? frames_.frame(joint.child) : std::nullopt;
    if (!frame) continue;
    const QVector3D from = vector_of(frame->translation), axis = vector_of(srf_engine::math::rotate(frame->rotation, {joint.axis[0], joint.axis[1], joint.axis[2]}));
    brush.draw_line(from, from + 0.05F * axis, QColor(255, 123, 213), 2.0);
  }
}

}  // namespace srf_viz::qt::scene
