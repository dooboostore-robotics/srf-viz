#include "map/layers/robot_layer.hpp"

#include <QPainter>
#include <QPolygonF>

#include <cmath>

#include "map/map_brush.hpp"
#include "map/map_camera.hpp"
#include "srf_engine/math.hpp"
#include "srf_viz/qt/robot_model.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt::map {

void RobotLayer::draw(const MapBrush& brush, const std::string&) {
  const auto body = frames_.frame("base_footprint");
  if (!body) return;
  const auto& camera = brush.camera();
  auto& painter = brush.painter();
  auto& robot = model_.robot_model();
  const auto parts = robot.visuals([this](const std::string& link) { return frames_.frame(link); });
  robot.draw_from_above(painter, parts, [&camera](double x, double y) { return camera.to_screen(x, y); }, camera.scale());

  const double yaw = srf_engine::math::yaw_of(body->rotation), c = std::cos(yaw), s = std::sin(yaw);
  const auto point = [&](double forward, double left) { return camera.to_screen(body->translation.x + c * forward - s * left, body->translation.y + s * forward + c * left); };
  painter.setBrush(parts.empty() ? QBrush(QColor(70, 140, 255, 200)) : QBrush(Qt::NoBrush));
  painter.setPen(QPen(parts.empty() ? QColor(210, 225, 255, 240) : QColor(70, 140, 255, 230), 1.5));
  painter.drawPolygon(QPolygonF({point(0.27, 0.0), point(-0.14, 0.12), point(-0.14, -0.12)}));
  painter.setBrush(Qt::NoBrush);
  painter.drawEllipse(point(0.0, 0.0), 3.0, 3.0);
}

}  // namespace srf_viz::qt::map
