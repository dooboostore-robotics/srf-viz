#include "scene/layers/costmap_voxels.hpp"

#include <QList>
#include <QPainter>

#include <algorithm>
#include <cstddef>
#include <map>

#include "scene/scene_brush.hpp"
#include "scene/scene_camera.hpp"
#include "scene/vectors.hpp"
#include "srf_engine/cloud_io.hpp"
#include "srf_engine/math.hpp"

namespace srf_viz::qt::scene {

void CostmapVoxels::show(const Cloud& cloud) {
  if (cloud == cloud_) return;
  cloud_ = cloud;
  points_.clear();
  std::vector<std::array<std::uint8_t, 3>> colors;  // not used: the 16th byte tells the cost
  (void)srf_engine::read_cloud(*cloud, points_, colors);
}

// shortcut: CPU (QPainter) 로 점마다 투영한다, 점이 많아 느려지면 OpenGL 로 옮긴다
void CostmapVoxels::draw(const SceneBrush& brush, const srf_engine::msgs::Transform& frame, double scale) const {
  // 웹 (navigation.ts drawVoxels3d) 과 같은 모양: 장애물 (점의 16 번째 바이트 ≥ 254) 은 불투명한 자홍 껍질 — 지붕 (255) 은 밝게, 팽창은 그 둘레의 옅은 안개 (비용이 낮을수록 옅다).
  // 안개를 먼저 그려 껍질이 위에 온다. shortcut: 깊이 정렬이 없어 뒤쪽 껍질이 앞 것 위에 그려질 수 있다, OpenGL 로 옮길 때 고친다
  const std::size_t step = cloud_->point_step;
  if (step < 16 || cloud_->data.size() < points_.size() * step) return;
  std::map<QRgb, QList<QPointF>> haze, shell;  // 같은 색끼리 한 번에
  for (std::size_t index = 0; index < points_.size(); ++index) {
    const auto& point = points_[index];
    const auto at = brush.camera().project(vector_of(srf_engine::math::apply(frame, srf_engine::msgs::Vector3{point[0], point[1], point[2]})));
    if (!at) continue;
    const int kind = std::max<int>(1, cloud_->data[index * step + 15]);
    if (kind >= 254) {
      shell[kind == 255 ? qRgb(255, 70, 225) : qRgb(165, 45, 145)] << *at;
    } else if (kind == 253) {
      haze[qRgba(0, 230, 255, 70)] << *at;
    } else {
      const int level = kind * 4 / 253;  // 0 ~ 3
      haze[qRgba(255, 120 + 25 * level, 40, 12 + 22 * level)] << *at;
    }
  }
  auto& painter = brush.painter();
  for (const auto& [rgba, points] : haze) {
    painter.setPen(QPen(QColor::fromRgba(rgba), 7.0 * scale, Qt::SolidLine, Qt::RoundCap));
    painter.drawPoints(points.constData(), static_cast<int>(points.size()));
  }
  for (const auto& [rgb, points] : shell) {
    painter.setPen(QPen(QColor(rgb), 5.0 * scale));
    painter.drawPoints(points.constData(), static_cast<int>(points.size()));
  }
}

}  // namespace srf_viz::qt::scene
