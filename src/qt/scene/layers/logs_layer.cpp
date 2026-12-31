#include "scene/layers/logs_layer.hpp"

#include <QFont>
#include <QPainter>
#include <QString>

#include <algorithm>
#include <cstddef>

#include "scene/scene_brush.hpp"
#include "scene/scene_camera.hpp"
#include "scene/scene_displays.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt::scene {

namespace {

QColor color_of(int level) {
  if (level >= 50) return {255, 120, 255};
  if (level >= 40) return {255, 110, 110};
  if (level >= 30) return {255, 210, 110};
  if (level < 20) return {140, 145, 155};
  return {200, 205, 215};
}

}  // namespace

void LogsLayer::paint(const SceneBrush& brush, const Apps&) {
  if (!displays_.on("logs")) return;
  const auto& logs = model_.logs();
  if (logs.empty()) return;
  auto& painter = brush.painter();
  QFont font("Menlo");
  font.setStyleHint(QFont::Monospace);
  font.setPixelSize(10);
  painter.setFont(font);
  constexpr int kLine = 13;
  const QSize view = brush.camera().view();
  const int count = std::min<int>(6, static_cast<int>(logs.size()));
  const int top = view.height() - 22 - count * kLine;
  painter.fillRect(QRect(10, top - 8, view.width() - 20, count * kLine + 12), QColor(8, 10, 14, 170));
  for (int i = 0; i < count; ++i) {
    const auto& log = logs[logs.size() - static_cast<std::size_t>(count - i)].log;
    painter.setPen(color_of(log.level));
    painter.drawText(16, top + i * kLine + 8, QString("[%1] [%2] %3").arg(log.level).arg(QString::fromStdString(log.name)).arg(QString::fromStdString(log.msg).left(140)));
  }
}

}  // namespace srf_viz::qt::scene
