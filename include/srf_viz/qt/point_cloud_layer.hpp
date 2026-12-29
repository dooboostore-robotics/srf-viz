#pragma once

#include <QObject>

#include <memory>

#include "srf_viz/core/point_boxes.hpp"

namespace srf_viz::qt {

class PointStyle;

// One cloud in the 3D view, drawn as its PointStyle says: points, or boxes that a worker makes (hundreds of ms for a big cloud; until they are there, the ones before or the points). Screen thread only
class PointCloudLayer final : public QObject {
  Q_OBJECT

 public:
  explicit PointCloudLayer(const PointStyle& style, QObject* parent = nullptr);

  void set_points(core::ColorPoints points);
  [[nodiscard]] const core::ColorPoints& points() const { return *points_; }
  [[nodiscard]] double box_size() const { return boxes_ ? boxes_->size : 0.0; }  // m, of the boxes that are drawn

  // scale = how big points are (SceneView::point_scale). moving = the eye moves: a big cloud is thinned out and true is returned
  bool draw(const core::ScreenMatrix& screen, core::PointCanvas& canvas, double scale, bool moving);

 signals:
  void changed();  // is to be drawn again

 private:
  struct Ask {  // what the boxes are made of
    std::shared_ptr<const core::ColorPoints> points;
    double size = 0.0;
    int min_points = 1;
    bool operator==(const Ask&) const = default;
  };
  void build_boxes();

  const PointStyle& style_;
  std::shared_ptr<const core::ColorPoints> points_ = std::make_shared<core::ColorPoints>();
  std::shared_ptr<const core::PointBoxes> boxes_;
  Ask built_;
  bool building_ = false;
};

}  // namespace srf_viz::qt
