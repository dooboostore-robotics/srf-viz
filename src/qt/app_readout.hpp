#pragma once
#include <QPointF>

#include <optional>

class QPainter;

namespace srf_viz::qt {

class VizModel;

// The line at the top left of the 2D and 3D views: "★ robot  x … y … z … yaw …" and the mouse on the map (web drawAppReadout). Nothing known = nothing drawn
void draw_app_readout(QPainter& painter, VizModel& model, std::optional<QPointF> cursor = std::nullopt);

}  // namespace srf_viz::qt
