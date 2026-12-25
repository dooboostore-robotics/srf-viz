#include "srf_viz/core/map/tools/brush_tool.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "srf_viz/core/map/map_scene.hpp"
#include "srf_viz/core/map/tools/tool_support.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

BrushTool::BrushTool(Callback on_paint, double radius) : on_paint_(std::move(on_paint)), radius_(radius) {}

std::string BrushTool::hints() const { return tr("Space paint · 1 free · 2 wall · 3 unknown · , . brush size"); }

bool BrushTool::on_key(const Key& key, MapScene& scene) {
  if (key == "space") {
    if (on_paint_) on_paint_(scene.cursor(), radius_, value_);
    return true;
  }
  if (key == "1") value_ = Cell::Free;
  else if (key == "2") value_ = Cell::Occupied;
  else if (key == "3") value_ = Cell::Unknown;
  else if (key == ",") radius_ = std::max(0.025, radius_ / 1.5);
  else if (key == ".") radius_ = std::min(5.0, radius_ * 1.5);
  else return false;
  return true;
}

bool BrushTool::on_pointer(const PointerEvent& event, MapScene& scene) {
  (void)scene;
  if (event.button != 1) return false;
  if (event.kind == PointerEvent::Kind::Press) painting_ = true;
  if (painting_ && on_paint_) on_paint_(event.world, radius_, value_);
  if (event.kind == PointerEvent::Kind::Release) painting_ = false;
  return true;
}

void BrushTool::draw(MapPainter& painter, const MapScene& scene) const {
  if (!scene.crosshair()) return;
  const Point2 c = scene.cursor();
  std::vector<Point2> ring;
  for (int i = 0; i <= 24; ++i) {
    const double a = 2.0 * std::numbers::pi * i / 24.0;
    ring.push_back({c.x + radius_ * std::cos(a), c.y + radius_ * std::sin(a)});
  }
  painter.polyline(ring, palette::kCursor, 1.0);
}

}  // namespace srf_viz::core
