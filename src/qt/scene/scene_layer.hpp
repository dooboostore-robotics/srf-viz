#pragma once

#include "drawing/layer.hpp"

namespace srf_viz::qt::scene {

class SceneBrush;

class SceneLayer : public drawing::Layer<SceneBrush> {};

}  // namespace srf_viz::qt::scene
