#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "srf_engine/msgs.hpp"

namespace srf_viz::qt::scene {

class SceneBrush;

// 높이 층 costmap (<name>/costmap_voxels): 그 높이에 색 점. 점은 받은 장마다 한 번 푼다
class CostmapVoxels {
 public:
  using Cloud = std::shared_ptr<const srf_engine::msgs::PointCloud2>;
  void show(const Cloud& cloud);
  void draw(const SceneBrush& brush, const srf_engine::msgs::Transform& frame, double scale) const;

 private:
  Cloud cloud_;
  std::vector<std::array<float, 3>> points_;
};

}  // namespace srf_viz::qt::scene
