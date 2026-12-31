#include "map/layers/odometry_layer.hpp"

#include <QPainter>
#include <QString>

#include <cmath>

#include "map/map_brush.hpp"
#include "map/map_camera.hpp"
#include "srf_engine/math.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt::map {

void OdometryLayer::draw(const MapBrush& brush, const std::string&) {
  if (const auto wheels = model_.odom()) draw_one(brush, *wheels, QColor(255, 95, 210, 230), "wheel odom");
  if (const auto filtered = model_.filtered()) draw_one(brush, *filtered, QColor(80, 220, 255, 230), "EKF filtered");
}

void OdometryLayer::draw_one(const MapBrush& brush, const srf_engine::msgs::Odometry& odometry, const QColor& color, const char* name) const {
  const auto frame = frames_.frame(odometry.header.frame_id);
  if (!frame) return;
  const auto& pose = odometry.pose.pose;
  const auto at = srf_engine::math::compose(*frame, {{pose.position.x, pose.position.y, pose.position.z}, pose.orientation});
  const double x = at.translation.x, y = at.translation.y, yaw = srf_engine::math::yaw_of(at.rotation);
  const QPointF origin = brush.camera().to_screen(x, y), tip = brush.camera().to_screen(x + std::cos(yaw) * 0.36, y + std::sin(yaw) * 0.36);
  auto& painter = brush.painter();
  painter.setPen(QPen(color, 2.0));
  painter.drawLine(origin, tip);
  brush.draw_head(tip, yaw, 0.05 * brush.camera().scale());
  painter.setPen(QColor(color.red(), color.green(), color.blue(), 210));
  painter.drawText(origin + QPointF(7.0, 10.0), QString::fromUtf8(name));
}

}  // namespace srf_viz::qt::map
