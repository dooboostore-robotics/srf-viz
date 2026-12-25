#include "srf_viz/core/map/layers/pose_list_layer.hpp"

#include <cmath>
#include <utility>

namespace srf_viz::core {

PoseListLayer::PoseListLayer(std::string id, std::string title, Source source, Color color, bool connect)
    : Layer(std::move(id), std::move(title)), source_(std::move(source)), color_(color), connect_(connect) {}

void PoseListLayer::draw(MapPainter& painter) const {
  const auto items = source_ ? source_() : std::vector<Item>{};
  if (connect_ && items.size() >= 2) {
    std::vector<Point2> line;
    line.reserve(items.size());
    for (const auto& item : items) line.push_back(item.pose.point());
    painter.polyline(line, color_, 1.0);
  }
  for (const auto& item : items) {
    if (item.show_heading) painter.arrow(item.pose, 6.0, color_);
    else painter.dot(item.pose.point(), color_, 1.5);
    if (!item.label.empty()) painter.text(item.pose.point(), item.label, color_);
  }
}

}  // namespace srf_viz::core
