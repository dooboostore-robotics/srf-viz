#pragma once

#include <QColor>

#include <map>
#include <string>

#include "srf_engine/msgs.hpp"

namespace srf_viz::qt {

// A see-through robot over the real one: links (RobotModel::moved_links) in the fixed frame
struct Ghost {
  std::map<std::string, srf_engine::msgs::Transform> links;
  QColor color;
};

}  // namespace srf_viz::qt
