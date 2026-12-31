#include "scene/layers/axes_layer.hpp"

#include <QString>

#include "scene/scene_brush.hpp"
#include "scene/vectors.hpp"
#include "srf_engine/math.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt::scene {

void AxesLayer::draw(const SceneBrush& brush, const std::string&) {
  brush.draw_axes(srf_engine::math::kIdentity, 0.6, {QColor(255, 80, 80), QColor(80, 255, 120), QColor(90, 140, 255)}, 2.0);
  if (!displays_.on("tf")) return;
  for (const auto& name : model_.tf_buffer().all_frames()) {
    const auto frame = frames_.frame(name);
    if (!frame) continue;
    brush.draw_axes(*frame, 0.12, {QColor(255, 90, 90, 200), QColor(90, 235, 120, 200), QColor(110, 150, 255, 200)}, 1.2);
    if (displays_.on("frame_names")) brush.draw_label(vector_of(frame->translation), QString::fromStdString(name), QColor(190, 200, 215, 190));  // off: the web writes no names here
  }
}

}  // namespace srf_viz::qt::scene
