#include "scene/layers/costmap_image.hpp"

#include <QPainter>
#include <QTransform>
#include <QVector4D>

#include <cstddef>

#include "scene/scene_brush.hpp"
#include "scene/scene_camera.hpp"
#include "srf_engine/math.hpp"
#include "srf_viz/qt/costmap_color.hpp"

namespace srf_viz::qt::scene {

void CostmapImage::show(const Grid& grid) {
  if (grid == grid_) return;
  grid_ = grid;
  image_ = {};
  const int width = static_cast<int>(grid->info.width), height = static_cast<int>(grid->info.height);
  if (width <= 0 || height <= 0 || grid->data.size() < static_cast<std::size_t>(width * height)) return;
  image_ = QImage(width, height, QImage::Format_ARGB32);
  image_.fill(Qt::transparent);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const QColor color = costmap_color(grid->data[static_cast<std::size_t>(y * width + x)]);
      if (color.alpha() != 0) image_.setPixelColor(x, height - 1 - y, color);
    }
  }
}

void CostmapImage::draw(const SceneBrush& brush, const srf_engine::msgs::Transform& corner) const {
  if (image_.isNull()) return;
  const auto& camera = brush.camera();
  const double width_m = image_.width() * grid_->info.resolution, height_m = image_.height() * grid_->info.resolution;
  // Row 0 of the picture is the far side (y = height_m). The pixel (u, v) goes to the screen by one 3 x 3 matrix: a map around the eye is drawn too, Qt cuts what is behind
  const auto clip = [&](double x, double y) {
    const auto at = srf_engine::math::apply(corner, srf_engine::msgs::Vector3{x, y, 0.0});
    return camera.matrix() * QVector4D(static_cast<float>(at.x), static_cast<float>(at.y), 0.002F, 1.0F);
  };
  const QVector4D origin = clip(0.0, height_m);
  const QVector4D along_u = (clip(width_m, height_m) - origin) / static_cast<float>(image_.width()), along_v = (clip(0.0, 0.0) - origin) / static_cast<float>(image_.height());
  const auto screen = [&view = camera.view()](const QVector4D& c) {
    return QVector3D((c.x() + c.w()) * 0.5F * static_cast<float>(view.width()), (c.w() - c.y()) * 0.5F * static_cast<float>(view.height()), c.w());
  };
  const QVector3D u = screen(along_u), v = screen(along_v), o = screen(origin);
  auto& painter = brush.painter();
  painter.save();
  painter.setTransform(QTransform(u.x(), u.y(), u.z(), v.x(), v.y(), v.z(), o.x(), o.y(), o.z()));
  painter.drawImage(QPointF(0.0, 0.0), image_);
  painter.restore();
}

}  // namespace srf_viz::qt::scene
