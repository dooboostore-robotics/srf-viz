#include "app_readout.hpp"

#include <QFontDatabase>
#include <QObject>
#include <QPainter>
#include <QStringList>

#include "srf_engine/math.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt {

void draw_app_readout(QPainter& painter, VizModel& model, std::optional<QPointF> cursor) {
  QStringList parts;
  for (const char* frame : {"map", "odom"}) {  // SLAM idle: no map → odom, so where it is in odom, and it says so
    try {
      const auto at = model.tf_buffer().lookup_transform(frame, "base_link").transform;
      const auto reference = model.focus_robot();
      parts << QString("%1%2  x %3  y %4  z %5 m  yaw %6°")
                   .arg(reference.empty() ? QObject::tr("srf-viz.common.robot_2") : "★ " + QString::fromStdString(model.app_label(reference)), QString(frame) == "map" ? "" : " (odom)")
                   .arg(at.translation.x, 0, 'f', 2)
                   .arg(at.translation.y, 0, 'f', 2)
                   .arg(at.translation.z, 0, 'f', 2)
                   .arg(srf_engine::math::yaw_of(at.rotation) * 180.0 / 3.14159265358979, 0, 'f', 0);
      break;
    } catch (const std::exception&) {
    }
  }
  if (cursor) parts << QObject::tr("srf-viz.map.cursor").arg(cursor->x(), 0, 'f', 2).arg(cursor->y(), 0, 'f', 2);
  if (parts.isEmpty()) return;
  const QString text = parts.join("   ·   ");
  QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
  font.setPixelSize(12);
  painter.setFont(font);
  painter.fillRect(QRect(8, 8, painter.fontMetrics().horizontalAdvance(text) + 12, 20), QColor(10, 14, 20, 179));
  painter.setPen(QColor("#c9d4e3"));
  painter.drawText(14, 22, text);
}

}  // namespace srf_viz::qt
