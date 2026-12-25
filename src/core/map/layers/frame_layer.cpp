#include "srf_viz/core/map/layers/frame_layer.hpp"

#include <cmath>
#include <utility>

namespace srf_viz::core {

FrameLayer::FrameLayer(std::string id, std::string title, const Frames& frames, std::string frame, Color color, std::string label,
                       bool visible)
    : Layer(std::move(id), std::move(title), visible), frames_(frames), frame_(std::move(frame)), color_(color), label_(std::move(label)) {}

std::optional<Pose2> FrameLayer::anchor() const { return frames_.pose(frame_); }

void FrameLayer::draw(MapPainter& painter) const {
  const auto pose = anchor();
  if (!pose) return;
  painter.arrow(*pose, 10.0, color_);
  if (!label_.empty()) painter.text(pose->point(), label_, color_);
}

}  // namespace srf_viz::core
