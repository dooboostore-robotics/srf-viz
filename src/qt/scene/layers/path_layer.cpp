#include "scene/layers/path_layer.hpp"

#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

#include "scene/scene_brush.hpp"
#include "scene/vectors.hpp"
#include "srf_engine/math.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt::scene {

PathLayer::PathLayer(std::string key, Path path, const QColor& color, VizModel& model, const SceneDisplays& displays) : AppLayer(std::move(key), model, displays), path_(path), color_(color) {}

void PathLayer::draw(const SceneBrush& brush, const std::string&) {
  const auto path = (model_.*path_)();
  if (!path || path->poses.empty()) return;
  const auto frame = frames_.frame(path->header.frame_id);
  if (!frame) return;
  std::vector<QVector3D> points;
  std::vector<double> headings;
  for (const auto& pose : path->poses) {
    const auto at = srf_engine::math::compose(*frame, transform_of(pose.pose));
    points.push_back(vector_of(at.translation) + QVector3D(0.0F, 0.0F, 0.03F));  // 높이 있는 경로 (드론) 는 그 높이에
    headings.push_back(srf_engine::math::yaw_of(at.rotation));
  }
  brush.draw_polyline(points, color_, 1.5);
  double gone = 1e9;
  for (std::size_t i = 0; i < points.size(); ++i) {
    const bool last = i + 1 == points.size();
    if (i > 0) gone += std::hypot(static_cast<double>(points[i].x() - points[i - 1].x()), static_cast<double>(points[i].y() - points[i - 1].y()));
    if (gone < 0.5 && !last) continue;
    gone = 0.0;
    brush.draw_dot(points[i], 2.0, color_);
    brush.draw_needle(points[i], headings[i], {.length = last ? 0.22 : 0.16, .z = 0.035}, color_, 1.4);
  }
}

}  // namespace srf_viz::qt::scene
