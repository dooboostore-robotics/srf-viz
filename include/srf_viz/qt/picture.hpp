#pragma once
#include <QImage>

#include "srf_engine/msgs.hpp"

namespace srf_viz::qt {

// The picture in a message: jpeg, rgb8 and bgr8 as they are; 16UC1 (depth in mm) 0.2 m blue → 3.0 m red, not measured = black (web drawDepth).
// every_other: only every other depth pixel, so that holes are easier to see. A null image = it cannot be shown
[[nodiscard]] QImage picture_of(const srf_engine::msgs::Image& image, bool every_other = false);

}  // namespace srf_viz::qt
