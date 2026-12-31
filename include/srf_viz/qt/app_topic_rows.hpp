#pragma once

#include <string>
#include <vector>

#include "srf_viz/qt/topic_row.hpp"

namespace srf_viz::qt {

// The topics that one chosen App publishes
struct AppTopicRows {
  std::string app;  // "" = no App is attached: what is in this one
  std::vector<TopicRow> rows;
};

}  // namespace srf_viz::qt
