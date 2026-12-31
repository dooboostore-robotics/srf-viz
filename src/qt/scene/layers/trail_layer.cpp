#include "scene/layers/trail_layer.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "scene/scene_brush.hpp"
#include "scene/scene_camera.hpp"
#include "scene/vectors.hpp"
#include "srf_engine/math.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt::scene {

void TrailLayer::clear() { trails_.clear(); }

void TrailLayer::keep_only(const Apps& apps) {
  std::erase_if(trails_, [&](const auto& trail) { return std::ranges::find(apps, trail.first) == apps.end(); });
}

void TrailLayer::draw(const SceneBrush& brush, const std::string& app) {
  const auto filtered = model_.filtered();
  const auto frame = filtered ? frames_.frame(filtered->header.frame_id) : std::nullopt;
  if (!frame) return;
  auto& trail = trails_[app];
  QVector3D here = vector_of(srf_engine::math::compose(*frame, transform_of(filtered->pose.pose)).translation);
  here.setZ(0.01F);
  if (trail.empty() || (here - trail.back()).length() > 0.02F) {
    if (trail.size() == 5000) trail.erase(trail.begin());
    trail.push_back(here);
  }
  if (trail.size() < 2) return;
  brush.draw_polyline(trail, QColor(80, 220, 255, 130), 1.5);
  const QColor color(80, 220, 255, 170);
  double gone = 0.0;
  for (std::size_t i = 1; i + 1 < trail.size(); ++i) {
    const QVector3D step = trail[i] - trail[i - 1];
    gone += static_cast<double>(step.length());
    if (gone < 1.0) continue;
    gone = 0.0;
    if (!brush.camera().project(trail[i])) continue;
    brush.draw_dot(trail[i], 2.0, color);
    brush.draw_needle(trail[i], std::atan2(static_cast<double>(step.y()), static_cast<double>(step.x())), {.length = 0.12, .z = 0.01}, color, 1.4);
  }
}

}  // namespace srf_viz::qt::scene
