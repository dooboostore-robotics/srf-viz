#include "map/map_camera.hpp"

#include <algorithm>
#include <cmath>

namespace srf_viz::qt::map {

void MapCamera::aim(const QSize& view, bool shown) {
  view_ = view;
  shown_ = shown;
}

void MapCamera::show(const Grid& map) {
  if (map != map_) {
    map_ = map;
    if (map && map->info.width != 0 && map->info.height != 0) {
      origin_x_ = map->info.origin.position.x;
      origin_y_ = map->info.origin.position.y;
      if (!fitted_) fit(map);
    }
  }
  if (!map_ && !centred_) fit(nullptr);
}

void MapCamera::fit(const Grid& map) {
  if (!map || map->info.width == 0 || map->info.height == 0 || map->info.resolution <= 0.0) {  // no map: the origin in the middle, as in the web
    scale_ = 60.0;
    offset_x_ = view_.width() / 2.0 + origin_x_ * scale_;
    offset_y_ = view_.height() / 2.0 - origin_y_ * scale_;
    centred_ = shown_;
    return;
  }
  constexpr double kMargin = 32.0;
  const double width = map->info.width * map->info.resolution, height = map->info.height * map->info.resolution;
  scale_ = std::min((view_.width() - kMargin) / width, (view_.height() - kMargin) / height);
  if (!(scale_ > 0.0)) scale_ = 20.0;
  offset_x_ = (view_.width() - width * scale_) / 2.0;
  offset_y_ = (view_.height() + height * scale_) / 2.0;
  fitted_ = shown_;
}

void MapCamera::approach(double x, double y) {
  const QPointF off = (QPointF(view_.width() / 2.0, view_.height() / 2.0) - to_screen(x, y)) * 0.15;
  offset_x_ += off.x(), offset_y_ += off.y();
}

void MapCamera::pan(const QPoint& by) { offset_x_ += by.x(), offset_y_ += by.y(); }

void MapCamera::zoom(const QPointF& mouse, int wheel) {
  const QPointF kept = to_map(mouse);
  scale_ = std::clamp(scale_ * std::exp(wheel / 600.0), 1.0, 800.0);
  offset_x_ = mouse.x() - (kept.x() - origin_x_) * scale_;
  offset_y_ = mouse.y() + (kept.y() - origin_y_) * scale_;
}

}  // namespace srf_viz::qt::map
