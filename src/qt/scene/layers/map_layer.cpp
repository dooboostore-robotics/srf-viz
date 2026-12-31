#include "scene/layers/map_layer.hpp"

#include <QPainter>

#include <cstddef>
#include <cstdint>
#include <vector>

#include "scene/scene_brush.hpp"
#include "scene/scene_camera.hpp"
#include "srf_engine/math.hpp"
#include "srf_viz/qt/app_scope.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt::scene {

void MapLayer::paint(const SceneBrush& brush, const Apps& apps) {
  const auto& floor = model_.floor_map();
  if (!floor) return AppLayer::paint(brush, apps);
  if (!displays_.on(key_)) return;
  const AppScope scope(floor->app);
  draw_grid(brush, floor->app.empty() ? floor->grid : now());
}

void MapLayer::draw(const SceneBrush& brush, const std::string&) { draw_grid(brush, now()); }

MapLayer::Grid MapLayer::now() const {  // SLAM is off: not its last map
  const auto slam = model_.slam_status();
  return !slam || slam->data != "idle" ? model_.map() : nullptr;
}

void MapLayer::draw_grid(const SceneBrush& brush, const Grid& grid) const {
  if (!grid) return;
  const std::size_t width = grid->info.width, height = grid->info.height, cells = width * height;
  if (cells == 0 || grid->data.size() != cells) return;
  const auto corner = frames_.corner(*grid);
  if (!corner) return;
  // RViz map 스타일: 모르는 곳=어두운 회색, 빈 곳=밝은 회색, 벽=흰색.
  // 한 프레임에 8만 칸을 project하므로 색깔별로 모아 drawPoints로 한 번에 그린다.
  std::vector<QPointF> unknown, free_space, occupied;
  unknown.reserve(cells * 3 / 4);
  free_space.reserve(cells / 4);
  occupied.reserve(cells / 20);
  const double resolution = grid->info.resolution;
  for (std::size_t y = 0; y < height; ++y) {
    for (std::size_t x = 0; x < width; ++x) {
      const auto cell = srf_engine::math::apply(*corner, srf_engine::msgs::Vector3{(static_cast<double>(x) + 0.5) * resolution, (static_cast<double>(y) + 0.5) * resolution, 0.0});
      const auto at = brush.camera().project(QVector3D(static_cast<float>(cell.x), static_cast<float>(cell.y), 0.01F));
      if (!at) continue;
      const std::int8_t value = grid->data[y * width + x];
      (value < 0 ? unknown : value >= 50 ? occupied : free_space).push_back(*at);
    }
  }
  const auto draw_points = [&painter = brush.painter()](const std::vector<QPointF>& points, const QColor& color, double size) {
    if (points.empty()) return;
    painter.setPen(QPen(color, size));
    painter.drawPoints(points.data(), static_cast<int>(points.size()));
  };
  draw_points(unknown, QColor(75, 78, 88, 170), 1.0);
  draw_points(free_space, QColor(185, 190, 200, 190), 1.0);
  draw_points(occupied, QColor(248, 249, 252, 245), 2.0);
}

}  // namespace srf_viz::qt::scene
