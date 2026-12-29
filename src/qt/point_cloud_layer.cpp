#include "srf_viz/qt/point_cloud_layer.hpp"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

#include "srf_viz/qt/background.hpp"
#include "srf_viz/qt/point_style.hpp"

namespace srf_viz::qt {

PointCloudLayer::PointCloudLayer(const PointStyle& style, QObject* parent) : QObject(parent), style_(style) { connect(&style, &PointStyle::changed, this, &PointCloudLayer::changed); }

void PointCloudLayer::set_points(core::ColorPoints points) {
  points_ = std::make_shared<const core::ColorPoints>(std::move(points));
  emit changed();
}

void PointCloudLayer::build_boxes() {
  const Ask ask{points_, style_.cell_size(), style_.min_points()};
  if (building_ || ask == built_) return;
  building_ = true;
  run_in_background(
      this, [ask] { return std::make_shared<const core::PointBoxes>(core::point_boxes(*ask.points, ask.size, static_cast<std::size_t>(ask.min_points))); },
      [this, ask](std::optional<std::shared_ptr<const core::PointBoxes>> boxes, const std::string&) {
        building_ = false;
        built_ = ask;
        boxes_ = boxes.value_or(nullptr);
        emit changed();
      });
}

bool PointCloudLayer::draw(const core::ScreenMatrix& screen, core::PointCanvas& canvas, double scale, bool moving) {
  if (style_.cells()) {
    build_boxes();
    if (boxes_) {
      core::draw_boxes(*boxes_, screen, canvas, style_.voxels());
      return false;
    }
  }
  const std::size_t stride = points_->count() / (moving ? 100000 : 1000000) + 1;
  core::draw_points(*points_, screen, canvas, {}, scale, stride);
  return moving && stride > 1;
}

}  // namespace srf_viz::qt
