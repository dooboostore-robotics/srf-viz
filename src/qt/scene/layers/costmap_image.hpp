#pragma once

#include <QImage>

#include <memory>

#include "srf_engine/msgs.hpp"

namespace srf_viz::qt::scene {

class SceneBrush;

// The costs of a costmap as a picture that lies on the floor. The picture is made once for each message
class CostmapImage {
 public:
  using Grid = std::shared_ptr<const srf_engine::msgs::OccupancyGrid>;
  void show(const Grid& grid);
  void draw(const SceneBrush& brush, const srf_engine::msgs::Transform& corner) const;  // corner: where its first cell begins

 private:
  Grid grid_;
  QImage image_;
};

}  // namespace srf_viz::qt::scene
