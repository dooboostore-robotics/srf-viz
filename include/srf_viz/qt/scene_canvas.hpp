#pragma once

#include <QImage>
#include <QMatrix4x4>

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "srf_viz/core/point_boxes.hpp"

class QPainter;

namespace srf_viz::qt {

class VizModel;

// A picture of points, boxes and faces with one depth buffer, painted on the CPU, for SceneView::add_underlay. It is kept while neither the eye nor the data changes (the scene is drawn 30 times a second)
class SceneCanvas {
 public:
  // screens = one for each of to_clip. moving = the eye moves: what is slow may be drawn roughly, true = it was (then it is drawn again when the eye stands still)
  using Draw = std::function<bool(const std::vector<core::ScreenMatrix>& screens, core::PointCanvas& canvas, bool moving)>;
  void paint(QPainter& painter, const std::vector<QMatrix4x4>& to_clip, const Draw& draw);
  void refresh() { image_ = {}; }  // the data changed

 private:
  QImage image_;
  std::vector<QMatrix4x4> to_clip_;
  bool rough_ = false;
};

[[nodiscard]] QImage to_image(const core::PointCanvas& canvas);

// A frame of an App → clip coordinates of the scene, from what an underlay is given (the map of the reference → clip). nullopt = where that frame is is not known
[[nodiscard]] std::optional<QMatrix4x4> frame_to_clip(const VizModel& model, const QMatrix4x4& map_to_clip, const std::string& app, const std::string& frame);

}  // namespace srf_viz::qt
