#include "scene/layers/goal_layer.hpp"

#include <QObject>
#include <QPainter>
#include <QString>

#include <cmath>

#include "scene/scene_brush.hpp"
#include "scene/scene_camera.hpp"
#include "scene/tools/goal_tool.hpp"
#include "srf_engine/math.hpp"

namespace srf_viz::qt::scene {

void GoalLayer::paint(const SceneBrush& brush, const Apps&) {
  const auto& goal = tool_.goal();
  const auto map = goal ? frames_.map() : std::nullopt;
  if (!map) return;
  const auto p = srf_engine::math::apply(*map, srf_engine::msgs::Vector3{goal->x, goal->y, goal->drawn_height()});
  const double yaw = goal->yaw + srf_engine::math::yaw_of(map->rotation);
  const QColor color = goal->draft ? QColor(255, 179, 107) : QColor(84, 209, 140);
  const auto at = [&](double forward, double side) {
    return QVector3D(static_cast<float>(p.x + std::cos(yaw) * forward - std::sin(yaw) * side), static_cast<float>(p.y + std::sin(yaw) * forward + std::cos(yaw) * side), static_cast<float>(p.z));
  };
  const QVector3D top = at(0.0, 0.0), end = at(0.6, 0.0);
  brush.draw_line(QVector3D(top.x(), top.y(), 0.0F), top, color, 2.0);
  brush.draw_line(top, end, color, 3.0);
  brush.draw_line(end, at(0.48, 0.07), color, 3.0);
  brush.draw_line(end, at(0.48, -0.07), color, 3.0);
  if (brush.camera().project(top)) brush.painter().setPen(Qt::NoPen);
  brush.draw_dot(top, goal->draft ? 6.0 : 4.0, color);
  brush.draw_label(top, QString("%1 m%2").arg(goal->z, 0, 'f', 2).arg(goal->draft ? " · " + QObject::tr("srf-viz.scene.go_sends_it") : QString()), QColor(201, 212, 227));
}

}  // namespace srf_viz::qt::scene
