#include "srf_viz/core/map/map_scene.hpp"

#include <algorithm>

#include "srf_viz/core/map/tools.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

MapScene::MapScene() : tool_(std::make_unique<ViewTool>()) {}

void MapScene::add_layer(std::unique_ptr<Layer> layer) {
  if (!layer) return;
  for (auto& existing : layers_) {
    if (existing->id() == layer->id()) {
      existing = std::move(layer);
      return;
    }
  }
  layers_.push_back(std::move(layer));
}

bool MapScene::remove_layer(const std::string& id) {
  return std::erase_if(layers_, [&](const auto& l) { return l->id() == id; }) != 0;
}

Layer* MapScene::layer(const std::string& id) const {
  for (const auto& l : layers_) {
    if (l->id() == id) return l.get();
  }
  return nullptr;
}

void MapScene::set_tool(std::unique_ptr<MapTool> tool) {
  tool_ = tool ? std::move(tool) : std::make_unique<ViewTool>();
  tool_changed.emit();
}

std::optional<Pose2> MapScene::anchor() const {
  const Layer* l = layer(anchor_layer_);
  return l != nullptr ? l->anchor() : std::nullopt;
}

bool MapScene::on_key(const Key& key) {
  if (tool_->on_key(key, *this)) {
    if (tool_->finished()) reset_tool();
    return true;
  }
  const double step_x = viewport_.width() / 8.0;
  const double step_y = viewport_.height() / 8.0;
  if (key == "up" || key == "down" || key == "left" || key == "right") {
    following_ = false;  // 손으로 밀면 따라가기를 푼다 (r 로 다시)
    fitted_map_ = true;
    viewport_.pan(key == "left" ? -step_x : key == "right" ? step_x : 0.0, key == "up" ? step_y : key == "down" ? -step_y : 0.0);
    return true;
  }
  if (key == "+" || key == "=") {
    fitted_map_ = true;
    viewport_.zoom(2.0);
    return true;
  }
  if (key == "-" || key == "_") {
    fitted_map_ = true;
    viewport_.zoom(0.5);
    return true;
  }
  if (key == "f") {
    following_ = false;
    fit();
    return true;
  }
  if (key == "r") {
    following_ = true;
    return true;
  }
  if (key == "esc" && dynamic_cast<ViewTool*>(tool_.get()) == nullptr) {
    reset_tool();  // 도구 취소
    return true;
  }
  return false;
}

bool MapScene::on_pointer(const PointerEvent& event) {
  if (!tool_->on_pointer(event, *this)) return false;
  if (tool_->finished()) reset_tool();
  return true;
}

void MapScene::update() {
  const Layer* map = layer("map");
  if (!fitted_map_ && map != nullptr && map->visible() && map->bounds()) {  // 점유 지도가 오면 한 번 그것에 맞춘다
    fit();
    fitted_ = fitted_map_ = true;
  } else if (!fitted_ && bounds()) {  // 지도가 없으면 처음 온 겹침들에
    fit();
    fitted_ = true;
  }
  if (!following_) return;
  const auto pose = anchor();
  if (!pose) return;
  // 지도 전체가 한 화면에 들어오면 지도를 고정하고 로봇 점이 움직이게 둔다
  if (const auto b = bounds(); b && viewport_.shows_all(*b)) return;
  viewport_.center_on(pose->point());
}

void MapScene::draw(MapPainter& painter) const {
  for (const auto& l : layers_) {
    if (l->visible()) l->draw(painter);
  }
  tool_->draw(painter, *this);
  if (crosshair_) painter.crosshair(palette::kCursor);
}

std::optional<Bounds> MapScene::bounds() const {
  std::optional<Bounds> all;
  for (const auto& l : layers_) {
    if (!l->visible()) continue;
    const auto b = l->bounds();
    if (!b) continue;
    if (!all) {
      all = b;
      continue;
    }
    all->min_x = std::min(all->min_x, b->min_x);
    all->min_y = std::min(all->min_y, b->min_y);
    all->max_x = std::max(all->max_x, b->max_x);
    all->max_y = std::max(all->max_y, b->max_y);
  }
  return all;
}

void MapScene::fit() {
  const Layer* map = layer("map");
  auto b = map != nullptr && map->visible() ? map->bounds() : std::nullopt;
  if (!b) b = bounds();
  if (b) viewport_.fit(*b);
}

std::string MapScene::hints() const {
  std::string text = tr("srf-viz.map_scene.move_zoom_f_fit_r");
  if (const auto extra = tool_->hints(); !extra.empty()) text += " · " + tool_->title() + ": " + extra + " · " + tr("srf-viz.map_scene.esc_end_the_tool");
  return text;
}

}  // namespace srf_viz::core
