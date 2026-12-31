#pragma once

#include "drawing/app_layer.hpp"
#include "drawing/displays.hpp"
#include "map/layer.hpp"
#include "map/map_frames.hpp"

namespace srf_viz::qt::map {

using AppLayer = drawing::AppLayer<Layer, drawing::Displays, MapFrames>;

}  // namespace srf_viz::qt::map
