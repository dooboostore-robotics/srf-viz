#include "srf_viz/qt/scene_canvas.hpp"

#include <QPainter>

#include "srf_engine/math.hpp"
#include "srf_viz/qt/app_scope.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt {

namespace {

core::ScreenMatrix screen_of(const QMatrix4x4& to_clip, QSize size) {
  core::ScreenMatrix screen;
  for (int c = 0; c < 4; ++c) {
    const auto column = static_cast<std::size_t>(c);
    const double w = to_clip(3, c);
    screen[0][column] = (to_clip(0, c) + w) * size.width() / 2.0;
    screen[1][column] = (w - to_clip(1, c)) * size.height() / 2.0;
    screen[2][column] = w;
  }
  return screen;
}

std::optional<srf_engine::msgs::Transform> in_fixed(const VizModel& model, const std::string& frame) {
  if (frame == model.fixed_frame()) return srf_engine::math::kIdentity;
  const auto at = model.transform_in_fixed(frame);
  return at ? std::optional(at->transform) : std::nullopt;
}

}  // namespace

QImage to_image(const core::PointCanvas& canvas) {
  QImage image(canvas.width, canvas.height, QImage::Format_ARGB32_Premultiplied);
  for (int y = 0; y < canvas.height; ++y) {
    auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
    const auto* pixel = &canvas.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(canvas.width)];
    for (int x = 0; x < canvas.width; ++x) line[x] = static_cast<QRgb>(pixel[x].load(std::memory_order_relaxed));  // the colours of splats are multiplied by their alpha already
  }
  return image;
}

void SceneCanvas::paint(QPainter& painter, const std::vector<QMatrix4x4>& to_clip, const Draw& draw) {
  const QSize size = painter.window().size();
  const bool moving = !image_.isNull() && to_clip_ != to_clip;
  if (image_.size() != size || moving || rough_) {
    std::vector<core::ScreenMatrix> screens;
    for (const auto& matrix : to_clip) screens.push_back(screen_of(matrix, size));
    core::PointCanvas canvas(size.width(), size.height());
    rough_ = draw(screens, canvas, moving);
    image_ = to_image(canvas);
    to_clip_ = to_clip;
  }
  painter.drawImage(0, 0, image_);
}

std::optional<QMatrix4x4> frame_to_clip(const VizModel& model, const QMatrix4x4& map_to_clip, const std::string& app, const std::string& frame) {
  const auto map = in_fixed(model, "map");  // of the reference
  const AppScope scope(app);
  const auto at = in_fixed(model, frame);
  if (!map || !at) return std::nullopt;
  const auto pose = srf_engine::math::compose(srf_engine::math::inverse(*map), *at);
  QMatrix4x4 matrix = map_to_clip;
  matrix.translate(static_cast<float>(pose.translation.x), static_cast<float>(pose.translation.y), static_cast<float>(pose.translation.z));
  matrix.rotate(QQuaternion(static_cast<float>(pose.rotation.w), static_cast<float>(pose.rotation.x), static_cast<float>(pose.rotation.y), static_cast<float>(pose.rotation.z)));
  return matrix;
}

}  // namespace srf_viz::qt
