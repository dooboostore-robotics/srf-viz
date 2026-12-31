#include "srf_viz/qt/map_view.hpp"

#include <QFont>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>

#include <algorithm>
#include <utility>

#include "app_readout.hpp"
#include "drawing/displays.hpp"
#include "map/layers/axes_layer.hpp"
#include "map/layers/costmap_layer.hpp"
#include "map/layers/goal_layer.hpp"
#include "map/layers/grid_layer.hpp"
#include "map/layers/map_layer.hpp"
#include "map/layers/odometry_layer.hpp"
#include "map/layers/overlay_layer.hpp"
#include "map/layers/path_layer.hpp"
#include "map/layers/robot_layer.hpp"
#include "map/layers/scan_layer.hpp"
#include "map/layers/trail_layer.hpp"
#include "map/layers/waypoints_layer.hpp"
#include "map/map_brush.hpp"
#include "map/map_camera.hpp"
#include "map/map_frames.hpp"
#include "map/tools/camera_tool.hpp"
#include "map/tools/pick_point.hpp"
#include "map/tools/pose_tool.hpp"
#include "srf_viz/qt/key_bindings.hpp"
#include "srf_viz/qt/robot_model.hpp"

namespace srf_viz::qt {

namespace {

template <class One, class All, class... Args>
One* add(All& all, Args&&... args) {
  auto one = std::make_unique<One>(std::forward<Args>(args)...);
  auto* kept = one.get();
  all.push_back(std::move(one));
  return kept;
}

}  // namespace

MapView2D::MapView2D(VizModel& model, QWidget* parent)
    : QWidget(parent),
      model_(model),
      camera_(std::make_unique<map::MapCamera>()),
      displays_(std::make_unique<drawing::Displays>(std::set<std::string>{"grid", "model", "axes", "scan", "map", "plan", "local_plan", "trail", "odom"})) {  // the costmaps are off until chosen, as in the web
  setMinimumSize(180, 150);
  setMouseTracking(true);
  setFocusPolicy(Qt::StrongFocus);
  setAttribute(Qt::WA_InputMethodEnabled, false);
  add_tools();
  add_layers();
}

MapView2D::~MapView2D() = default;

void MapView2D::add_tools() {
  using namespace map;
  pick_ = add<PickPoint>(tools_, *camera_);
  pose_ = add<PoseTool>(tools_, *camera_);
  const auto* camera = add<CameraTool>(tools_, *camera_);
  for (const auto& tool : tools_) {
    connect(tool.get(), &Tool::changed, this, [this] { update(); });
    connect(tool.get(), &Tool::cursor_changed, this, [this](const std::optional<Qt::CursorShape>& shape) { shape ? setCursor(*shape) : unsetCursor(); });
  }
  connect(pose_, &PoseTool::posed, this, &MapView2D::tool_pose);
  connect(pose_, &PoseTool::finished, this, [this] { set_tool(""); });
  connect(camera, &CameraTool::follow_ended, this, [this] { set_follow(false); });
}

void MapView2D::add_layers() {
  using namespace map;
  add<MapLayer>(layers_, model_, *displays_);
  add<GridLayer>(layers_, *displays_);
  add<CostmapLayer>(layers_, "global_costmap", &VizModel::global_costmap, 0.55, model_, *displays_);
  add<CostmapLayer>(layers_, "local_costmap", &VizModel::local_costmap, 0.6, model_, *displays_);
  add<AxesLayer>(layers_, model_, *displays_);
  add<PathLayer>(layers_, "plan", &VizModel::plan, QColor(80, 235, 130, 230), model_, *displays_);
  add<PathLayer>(layers_, "local_plan", &VizModel::local_plan, QColor(255, 220, 90, 200), model_, *displays_);
  waypoints_ = add<WaypointsLayer>(layers_);
  goal_ = add<GoalLayer>(layers_);
  add<ScanLayer>(layers_, model_, *displays_);
  add<TrailLayer>(layers_, model_, *displays_);
  add<OdometryLayer>(layers_, model_, *displays_);
  add<RobotLayer>(layers_, model_, *displays_);
  overlays_ = add<OverlayLayer>(layers_);
}

void MapView2D::set_enabled(const std::string& key, bool on) {
  displays_->set(key, on);
  update();
}

bool MapView2D::enabled(const std::string& key) const { return displays_->on(key); }

bool MapView2D::draws(const std::string& key) const { return displays_->draws(key); }

void MapView2D::set_app_draws(std::function<bool(const std::string& key)> draws) { displays_->set_app_draws(std::move(draws)); }

void MapView2D::fit_map() {
  camera_->aim(size(), isVisible());
  camera_->fit(model_.map());
  update();
}

void MapView2D::set_follow(bool follow) {
  if (camera_->follow() == follow) return;
  camera_->set_follow(follow);
  update();
  emit follow_changed(follow);
}

bool MapView2D::follow() const { return camera_->follow(); }

void MapView2D::set_tool(const std::string& tool) {
  using Use = map::PoseTool::Use;
  const Use use = tool == "initialpose" ? Use::InitialPose : tool == "goal" ? Use::Goal : tool == "multi" ? Use::Waypoints : Use::None;
  pose_->choose(use);
  tool_ = use == Use::None ? std::string{} : tool;
  emit tool_changed(QString::fromStdString(tool_));
  update();
}

void MapView2D::set_waypoints(const std::vector<std::tuple<double, double, double>>& waypoints) {
  waypoints_->set_waypoints(waypoints);
  update();
}

void MapView2D::set_goal(std::optional<std::tuple<double, double, double>> goal) {
  goal_->set_goal(goal);
  update();
}

void MapView2D::add_overlay(Overlay overlay) { overlays_->drawings.add(std::move(overlay)); }

void MapView2D::set_names(Overlay names) { overlays_->names = std::move(names); }

void MapView2D::pick_point(Pick pick) { pick_->ask(std::move(pick)); }

void MapView2D::paintEvent(QPaintEvent*) {
  QPainter painter(this);
  painter.fillRect(rect(), QColor("#080b10"));
  QFont font("Menlo");
  font.setPixelSize(11);
  painter.setFont(font);
  camera_->aim(size(), isVisible());
  camera_->show(model_.map());
  if (camera_->follow() && !dragging())  // a goal keeps the direction that was drawn
    if (const auto robot = map::MapFrames(model_).robot()) camera_->approach(robot->translation.x, robot->translation.y);
  const map::MapBrush brush(painter, *camera_);
  const auto apps = model_.drawn_apps();
  for (const auto& layer : layers_) {
    layer->keep_only(apps);
    layer->paint(brush, apps);
  }
  for (const auto& tool : tools_) tool->draw(brush);
  draw_app_readout(painter, model_, underMouse() ? cursor_ : std::nullopt);
  model_.robot_model().draw_note(painter, rect());
}

void MapView2D::resizeEvent(QResizeEvent* event) {
  QWidget::resizeEvent(event);
  if (!camera_->fitted()) fit_map();
}

void MapView2D::ask_tools(bool (map::Tool::*what)(const drawing::Pointer&), const QMouseEvent& event, const QPoint& by) {
  const drawing::Pointer pointer{event.position(), by, event.button(), event.buttons(), event.modifiers()};
  for (const auto& tool : tools_)
    if ((tool.get()->*what)(pointer)) return;
}

void MapView2D::mousePressEvent(QMouseEvent* event) {
  setFocus(Qt::MouseFocusReason);
  last_mouse_ = event->position().toPoint();
  ask_tools(&map::Tool::press, *event);
}

void MapView2D::mouseMoveEvent(QMouseEvent* event) {
  cursor_ = camera_->to_map(event->position());  // 정보 줄의 커서 좌표 (웹처럼 머리 줄이 아니라 지도 위)
  const QPoint now = event->position().toPoint();
  ask_tools(&map::Tool::move, *event, now - std::exchange(last_mouse_, now));
  update();
}

void MapView2D::mouseReleaseEvent(QMouseEvent* event) { ask_tools(&map::Tool::release, *event); }

void MapView2D::wheelEvent(QWheelEvent* event) {
  camera_->zoom(event->position(), event->angleDelta().y());
  update();
}

void MapView2D::keyPressEvent(QKeyEvent* event) {
  if (event->key() == Qt::Key_Escape && pick_->asked()) return pick_point(nullptr);
  if (event->key() == Qt::Key_Escape && dragging()) return cancel_drag();
  if (event->isAutoRepeat()) return;
  if (qwerty_key(event) == Qt::Key_F) return set_follow(!follow());
  QWidget::keyPressEvent(event);
}

void MapView2D::focusOutEvent(QFocusEvent* event) {
  QWidget::focusOutEvent(event);
  cancel_drag();
}

void MapView2D::hideEvent(QHideEvent* event) {  // another tab, or the window is gone. In a window that is not the active one no focus is lost then
  QWidget::hideEvent(event);
  cancel_drag();
}

bool MapView2D::dragging() const {
  return std::ranges::any_of(tools_, [](const auto& tool) { return tool->dragging(); });
}

void MapView2D::cancel_drag() {
  for (const auto& tool : tools_) tool->cancel();
}

}  // namespace srf_viz::qt
