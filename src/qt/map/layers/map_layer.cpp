#include "map/layers/map_layer.hpp"

#include <algorithm>

#include "map/map_brush.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt::map {

namespace {

QColor map_color(int value) {
  if (value < 0) return QColor(0, 0, 0, 0);  // the unknown stays the background, as in the web
  return value >= 65 ? QColor(28, 34, 44) : QColor(150, 160, 172);
}

}  // namespace

MapLayer::MapLayer(VizModel& model, const drawing::Displays& displays) : AppLayer("map", model, displays), floor_(map_color) {}

void MapLayer::keep_only(const Apps& apps) {
  std::erase_if(maps_, [&](const auto& kept) { return std::ranges::find(apps, kept.first) == apps.end(); });
}

void MapLayer::paint(const MapBrush& brush, const Apps& apps) {
  const auto& floor = model_.floor_map();
  if (!floor) return AppLayer::paint(brush, apps);
  if (!displays_.on(key_)) return;
  const AppScope scope(floor->app);
  floor_.draw(brush, floor->app.empty() ? floor->grid : now());
}

void MapLayer::draw(const MapBrush& brush, const std::string& app) { maps_.try_emplace(app, map_color).first->second.draw(brush, now()); }

drawing::GridImage::Grid MapLayer::now() const {  // idle이면 옛 지도 숨김
  const auto slam = model_.slam_status();
  return !slam || slam->data != "idle" ? model_.map() : nullptr;
}

}  // namespace srf_viz::qt::map
