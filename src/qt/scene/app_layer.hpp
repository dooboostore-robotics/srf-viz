#pragma once

#include "drawing/app_layer.hpp"
#include "scene/scene_displays.hpp"
#include "scene/scene_frames.hpp"
#include "scene/scene_layer.hpp"

namespace srf_viz::qt::scene {

using AppLayer = drawing::AppLayer<SceneLayer, SceneDisplays, SceneFrames>;

}  // namespace srf_viz::qt::scene
