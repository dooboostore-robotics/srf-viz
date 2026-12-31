#pragma once

#include <QColor>
#include <QPointF>

class QPainter;

namespace srf_viz::qt::map {

class MapCamera;

// Arrows on the picture of the 2D view that is being painted. Angles are those of the map, points and lengths are px
class MapBrush {
 public:
  MapBrush(QPainter& painter, const MapCamera& camera) : painter_(painter), camera_(camera) {}

  [[nodiscard]] QPainter& painter() const { return painter_; }
  [[nodiscard]] const MapCamera& camera() const { return camera_; }

  void draw_arrow(const QPointF& start, double yaw, double length, const QColor& color) const;
  void draw_head(const QPointF& tip, double yaw, double size) const;  // a slimmer one, with the pen that is set

 private:
  QPainter& painter_;
  const MapCamera& camera_;
};

}  // namespace srf_viz::qt::map
