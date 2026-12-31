#pragma once

#include <QPointF>

#include <functional>

#include "drawing/plugin_drawings.hpp"
#include "map/layer.hpp"

class QPainter;

namespace srf_viz::qt::map {

// What plugins draw over the map, and the names of the Apps over all of that
class OverlayLayer final : public Layer {
 public:
  using Overlay = std::function<void(QPainter& painter, const std::function<QPointF(double, double)>& at, double zoom)>;
  void paint(const MapBrush& brush, const Apps& apps) override;

  drawing::PluginDrawings<Overlay> drawings;
  Overlay names;
};

}  // namespace srf_viz::qt::map
