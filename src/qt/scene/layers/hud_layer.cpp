#include "scene/layers/hud_layer.hpp"

#include <QFont>
#include <QObject>
#include <QPainter>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <limits>

#include "scene/scene_brush.hpp"
#include "scene/scene_camera.hpp"
#include "scene/scene_displays.hpp"
#include "srf_engine/math.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt::scene {

HudLayer::HudLayer(const VizModel& model, const SceneDisplays& displays) : model_(model), displays_(displays), frames_(model) { clock_.start(); }

void HudLayer::count_picture() {
  ++pictures_;
  const qint64 elapsed = clock_.elapsed();
  if (elapsed < 1000) return;
  fps_ = pictures_ * 1000.0 / static_cast<double>(elapsed);
  pictures_ = 0;
  clock_.restart();
}

void HudLayer::paint(const SceneBrush& brush, const Apps&) {
  count_picture();
  if (!displays_.on("status")) return;
  double nearest = std::numeric_limits<double>::infinity();
  if (const auto scan = model_.scan())
    for (const float range : scan->ranges)
      if (std::isfinite(range)) nearest = std::min(nearest, static_cast<double>(range));
  QString pose = QObject::tr("srf-viz.scene.robot_no_tf");
  if (const auto robot = frames_.robot())
    pose = QObject::tr("srf-viz.scene.pose_x_y_z_yaw")
               .arg(robot->translation.x, 0, 'f', 2)
               .arg(robot->translation.y, 0, 'f', 2)
               .arg(frames_.body()->z, 0, 'f', 2)
               .arg(srf_engine::math::to_rpy(robot->rotation).yaw * 180.0 / srf_engine::math::kPi, 0, 'f', 0);
  const auto map = model_.map();
  const QStringList lines{"srf viz",
                          QObject::tr("srf-viz.scene.fixed_follow_fps")
                              .arg(QString::fromStdString(model_.fixed_frame()))
                              .arg(brush.camera().follow() ? QObject::tr("srf-viz.common.on") : QObject::tr("srf-viz.common.off"))
                              .arg(fps_, 0, 'f', 1),
                          pose, QObject::tr("srf-viz.scene.nearest_scan_m").arg(std::isfinite(nearest) ? QString::number(nearest, 'f', 2) : QString("-")),
                          map ? QObject::tr("srf-viz.scene.map_x").arg(map->info.width).arg(map->info.height) : QObject::tr("srf-viz.scene.map")};
  auto& painter = brush.painter();
  QFont font("Menlo");
  font.setStyleHint(QFont::Monospace);
  font.setPixelSize(11);
  painter.setFont(font);
  constexpr int kLine = 15;
  painter.fillRect(QRect(10, 10, 330, static_cast<int>(lines.size()) * kLine + 14), QColor(8, 10, 14, 175));
  painter.setPen(QColor(225, 230, 240));
  for (int i = 0; i < lines.size(); ++i) painter.drawText(18, 26 + i * kLine, lines[i]);
}

}  // namespace srf_viz::qt::scene
