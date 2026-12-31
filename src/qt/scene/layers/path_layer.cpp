#include "scene/layers/path_layer.hpp"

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
  for (const auto& pose : path->poses) points.push_back(vector_of(srf_engine::math::compose(*frame, transform_of(pose.pose)).translation) + QVector3D(0.0F, 0.0F, 0.03F));  // 높이 있는 경로 (드론) 는 그 높이에
  brush.draw_polyline(points, color_, 1.5);
}

}  // namespace srf_viz::qt::scene
