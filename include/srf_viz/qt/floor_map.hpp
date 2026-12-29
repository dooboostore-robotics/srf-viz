#pragma once

#include <memory>
#include <string>

#include "srf_engine/msgs.hpp"

namespace srf_viz::qt {

// The one map that lies on the floor of the 2D and 3D views for all the Apps (web host.setMapSource): the map an App has now, or a grid that a plugin gives. Neither = no map
struct FloorMap {
  std::string app;
  std::shared_ptr<const srf_engine::msgs::OccupancyGrid> grid;  // used when there is no app
};

}  // namespace srf_viz::qt
