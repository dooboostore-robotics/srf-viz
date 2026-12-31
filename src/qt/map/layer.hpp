#pragma once

#include "drawing/layer.hpp"

namespace srf_viz::qt::map {

class MapBrush;

class Layer : public drawing::Layer<MapBrush> {};

}  // namespace srf_viz::qt::map
