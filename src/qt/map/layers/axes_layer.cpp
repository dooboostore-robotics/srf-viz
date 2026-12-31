#include "map/layers/axes_layer.hpp"

#include <QFont>
#include <QPainter>
#include <QString>

#include <cmath>

#include "map/map_brush.hpp"
#include "map/map_camera.hpp"
#include "srf_engine/math.hpp"
#include "srf_tf/buffer.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt::map {

void AxesLayer::draw(const MapBrush& brush, const std::string&) {
  constexpr double kLength = 0.16, kOutside = 20.0;  // m, px
  const auto& camera = brush.camera();
  const QRectF seen = QRectF(QPointF(0, 0), camera.view()).adjusted(-kOutside, -kOutside, kOutside, kOutside);
  auto& painter = brush.painter();
  painter.save();
  QFont font("Menlo");
  font.setPixelSize(10);
  painter.setFont(font);
  for (const auto& name : model_.tf_buffer().all_frames()) {
    const auto frame = frames_.frame(name);
    if (!frame) continue;
    const double x = frame->translation.x, y = frame->translation.y, yaw = srf_engine::math::yaw_of(frame->rotation);
    const QPointF origin = camera.to_screen(x, y);
    if (origin.x() < seen.left() || origin.y() < seen.top() || origin.x() > seen.right() || origin.y() > seen.bottom()) continue;
    painter.setPen(QPen(QColor(255, 90, 90, 220), 1.6));
    painter.drawLine(origin, camera.to_screen(x + std::cos(yaw) * kLength, y + std::sin(yaw) * kLength));
    painter.setPen(QPen(QColor(90, 235, 120, 220), 1.6));
    painter.drawLine(origin, camera.to_screen(x + std::cos(yaw + 1.5707963) * kLength, y + std::sin(yaw + 1.5707963) * kLength));
    if (name == "map" || name == "odom" || name == "base_footprint" || name == "base_link") {
      painter.setPen(QColor(190, 200, 215, 200));
      painter.drawText(origin + QPointF(7.0, -7.0), QString::fromStdString(name));
    }
  }
  painter.restore();
}

}  // namespace srf_viz::qt::map
