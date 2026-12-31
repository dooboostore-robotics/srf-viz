#pragma once

#include <QColor>
#include <QImage>

#include <memory>

#include "srf_engine/msgs.hpp"

namespace srf_viz::qt::drawing {

// The cells of a map or a costmap as a picture, the last row of cells at the top. It is made once for each message
class GridImage {
 public:
  using Grid = std::shared_ptr<const srf_engine::msgs::OccupancyGrid>;
  using Color = QColor (*)(int value);
  explicit GridImage(Color color) : color_(color) {}

  void show(const Grid& grid);
  [[nodiscard]] const Grid& grid() const { return grid_; }
  [[nodiscard]] const QImage& image() const { return image_; }  // null = the message has fewer cells than it says

 private:
  const Color color_;
  Grid grid_;
  QImage image_;
};

}  // namespace srf_viz::qt::drawing
