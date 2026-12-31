#pragma once

#include <QPoint>
#include <QPointF>
#include <QSize>

#include <memory>

#include "srf_engine/msgs.hpp"

namespace srf_viz::qt::map {

// Where the 2D view looks: how many px a metre is, and where a point of the map is on the screen. It is measured from the corner of the map of the reference,
// so that a map that grows does not move under the eye
class MapCamera {
 public:
  using Grid = std::shared_ptr<const srf_engine::msgs::OccupancyGrid>;

  void aim(const QSize& view, bool shown);  // for the next picture. shown: a view that is hidden has not its size yet, so it is fitted again
  void show(const Grid& map);               // at every picture. The first map is fitted; as long as there is none, the origin is in the middle
  void fit(const Grid& map);                // all of it in the view
  [[nodiscard]] bool fitted() const { return fitted_; }
  [[nodiscard]] bool has_map() const { return map_ != nullptr; }

  void set_follow(bool follow) { follow_ = follow; }
  [[nodiscard]] bool follow() const { return follow_; }
  void approach(double x, double y);  // a part of the way there, at every picture

  void pan(const QPoint& by);                 // px that the mouse went
  void zoom(const QPointF& mouse, int wheel);  // the point under the mouse stays there

  [[nodiscard]] QPointF to_screen(double x, double y) const { return {offset_x_ + (x - origin_x_) * scale_, offset_y_ - (y - origin_y_) * scale_}; }
  [[nodiscard]] QPointF to_map(const QPointF& screen) const { return {origin_x_ + (screen.x() - offset_x_) / scale_, origin_y_ + (offset_y_ - screen.y()) / scale_}; }
  [[nodiscard]] double scale() const { return scale_; }  // px of a metre
  [[nodiscard]] const QSize& view() const { return view_; }

 private:
  Grid map_;
  QSize view_{1, 1};
  bool shown_ = false;
  bool follow_ = true;
  bool fitted_ = false;
  bool centred_ = false;  // without a map
  double scale_ = 50.0;
  double origin_x_ = 0.0, origin_y_ = 0.0;  // the corner of the map, m
  double offset_x_ = 0.0, offset_y_ = 0.0;  // where it is on the screen
};

}  // namespace srf_viz::qt::map
