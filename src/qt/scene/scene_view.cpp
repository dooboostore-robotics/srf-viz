#include "srf_viz/qt/scene_view.hpp"

#include <QFocusEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>

#include <algorithm>
#include <initializer_list>
#include <utility>

#include "app_readout.hpp"
#include "part_painter.hpp"
#include "scene/layers/arm_preview_layer.hpp"
#include "scene/layers/axes_layer.hpp"
#include "scene/layers/costmap_layer.hpp"
#include "scene/layers/ghost_layer.hpp"
#include "scene/layers/goal_layer.hpp"
#include "scene/layers/grid_layer.hpp"
#include "scene/layers/hud_layer.hpp"
#include "scene/layers/imu_layer.hpp"
#include "scene/layers/joint_axes_layer.hpp"
#include "scene/layers/logs_layer.hpp"
#include "scene/layers/map_layer.hpp"
#include "scene/layers/odometry_layer.hpp"
#include "scene/layers/overlay_layer.hpp"
#include "scene/layers/path_layer.hpp"
#include "scene/layers/robot_layer.hpp"
#include "scene/layers/scan_layer.hpp"
#include "scene/layers/trail_layer.hpp"
#include "scene/layers/underlay_layer.hpp"
#include "scene/layers/waypoints_layer.hpp"
#include "scene/scene_brush.hpp"
#include "scene/scene_camera.hpp"
#include "scene/scene_displays.hpp"
#include "scene/scene_frames.hpp"
#include "scene/tools/arm_target.hpp"
#include "scene/tools/camera_tool.hpp"
#include "scene/tools/goal_tool.hpp"
#include "scene/tools/pick_point.hpp"
#include "scene/tools/pose_tool.hpp"
#include "scene/vectors.hpp"
#include "srf_engine/math.hpp"
#include "srf_viz/qt/key_bindings.hpp"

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

SceneView::SceneView(VizModel& model, QWidget* parent)
    : QWidget(parent), model_(model), camera_(std::make_unique<scene::SceneCamera>()), displays_(std::make_unique<scene::SceneDisplays>()), parts_(std::make_unique<PartPainter>()) {
  setFocusPolicy(Qt::StrongFocus);
  // 한글 IME가 키를 조합해 버리지 않게 한다 (W/A/S/D가 ㅈ/ㅁ/ㄴ/ㅇ으로 바뀌어도 key_bindings가 복원).
  setAttribute(Qt::WA_InputMethodEnabled, false);
  setMouseTracking(true);
  setMinimumSize(320, 240);
  add_tools();
  add_layers();
}

SceneView::~SceneView() = default;

void SceneView::add_tools() {
  using namespace scene;
  pick_ = add<PickPoint>(tools_, model_, *camera_);
  arm_ = add<ArmTarget>(tools_, model_, *camera_);
  goal_ = add<GoalTool>(tools_, model_, *camera_);
  pose_ = add<PoseTool>(tools_, *camera_);
  const auto* camera = add<CameraTool>(tools_, *camera_);
  for (const auto& tool : tools_) {
    connect(tool.get(), &SceneTool::changed, this, [this] { update(); });
    connect(tool.get(), &SceneTool::cursor_changed, this, [this](const std::optional<Qt::CursorShape>& shape) { shape ? setCursor(*shape) : unsetCursor(); });
  }
  connect(arm_, &ArmTarget::dragged, this, &SceneView::moveit_target_dragged);
  connect(arm_, &ArmTarget::grip_dragged, this, &SceneView::moveit_grip_dragged);
  connect(arm_, &ArmTarget::drag_finished, this, &SceneView::moveit_drag_finished);
  connect(arm_, &ArmTarget::drag_cancelled, this, &SceneView::moveit_drag_cancelled);
  connect(goal_, &GoalTool::draft_changed, this, &SceneView::goal_draft_changed);
  connect(pose_, &PoseTool::posed, this, &SceneView::tool_pose);
  connect(pose_, &PoseTool::finished, this, [this] { set_tool(""); });
  connect(camera, &CameraTool::follow_ended, this, [this] { set_follow(false); });
}

void SceneView::add_layers() {
  using namespace scene;
  add<GridLayer>(layers_, *displays_);
  add<MapLayer>(layers_, model_, *displays_);
  add<CostmapLayer>(layers_, "global_costmap", &VizModel::global_costmap, &VizModel::global_costmap_voxels, 0.6, model_, *displays_);
  add<CostmapLayer>(layers_, "local_costmap", &VizModel::local_costmap, &VizModel::local_costmap_voxels, 0.7, model_, *displays_);
  underlays_ = add<UnderlayLayer>(layers_, model_);
  add<PathLayer>(layers_, "plan", &VizModel::plan, QColor(80, 235, 130, 230), model_, *displays_);
  add<PathLayer>(layers_, "local_plan", &VizModel::local_plan, QColor(255, 220, 90, 220), model_, *displays_);
  trail_ = add<TrailLayer>(layers_, model_, *displays_);
  add<AxesLayer>(layers_, model_, *displays_);
  add<JointAxesLayer>(layers_, model_, *displays_);
  add<RobotLayer>(layers_, model_, *displays_, *parts_);
  ghosts_ = add<GhostLayer>(layers_, model_, *parts_);
  add<ArmPreviewLayer>(layers_, model_, *parts_, *arm_);
  add<ScanLayer>(layers_, model_, *displays_);
  add<ImuLayer>(layers_, model_, *displays_);
  add<OdometryLayer>(layers_, model_, *displays_);
  waypoints_ = add<WaypointsLayer>(layers_, model_);
  add<GoalLayer>(layers_, model_, *goal_);
  overlays_ = add<OverlayLayer>(layers_, model_);
  add<LogsLayer>(texts_, model_, *displays_);
  add<HudLayer>(texts_, model_, *displays_);
}

void SceneView::set_enabled(const std::string& key, bool value) {
  displays_->set(key, value);
  if (key == "trail" && !value) trail_->clear();
  update();
}

bool SceneView::enabled(const std::string& key) const { return displays_->on(key); }

bool SceneView::draws(const std::string& key) const { return displays_->draws(key); }

void SceneView::set_app_draws(std::function<bool(const std::string& key)> draws) { displays_->set_app_draws(std::move(draws)); }

void SceneView::set_point_scale(double scale) {
  displays_->set_point_scale(scale);
  update();
}

double SceneView::point_scale() const { return displays_->point_scale(); }

void SceneView::set_follow(bool follow) {
  camera_->set_follow(follow);
  emit follow_changed(follow);
  update();
}

bool SceneView::follow() const { return camera_->follow(); }

void SceneView::set_camera_distance(double distance) {
  camera_->set_distance(distance);
  update();
}

void SceneView::reset_camera() {
  camera_->reset();
  trail_->clear();
  emit follow_changed(camera_->follow());
  update();
}

void SceneView::look_from(double yaw, double pitch, double distance, const QVector3D& target) {
  camera_->set_home({yaw, pitch, distance, target});
  reset_camera();
}

void SceneView::set_tool(const std::string& tool) {
  using Use = scene::PoseTool::Use;
  pose_->choose(tool == "initialpose" ? Use::InitialPose : tool == "multi" ? Use::Waypoints : Use::None);
  goal_->choose(tool == "goal");
  tool_ = tool == "initialpose" || tool == "goal" || tool == "multi" ? tool : std::string{};
  emit tool_changed(QString::fromStdString(tool_));
  update();
}

void SceneView::set_waypoints(const std::vector<std::tuple<double, double, double>>& waypoints) {
  waypoints_->set_waypoints(waypoints);
  update();
}

void SceneView::set_goal(std::optional<GoalMarker> goal) { goal_->set_goal(goal); }

const std::optional<GoalMarker>& SceneView::goal() const { return goal_->goal(); }

void SceneView::set_ghosts(std::vector<Ghost> ghosts) {
  ghosts_->set_ghosts(std::move(ghosts));
  update();
}

void SceneView::set_arm_preview(ArmPreview preview) {
  arm_->set_preview(std::move(preview));
  update();
}

void SceneView::clear_arm_preview() {
  arm_->clear();
  update();
}

void SceneView::let_go() { arm_->let_go(); }

void SceneView::set_moveit_interactive(bool enabled) { arm_->set_interactive(enabled); }

void SceneView::add_overlay(Overlay overlay) { overlays_->drawings.add(std::move(overlay)); }

void SceneView::set_names(Overlay names) { overlays_->names = std::move(names); }

void SceneView::add_underlay(Underlay underlay) { underlays_->drawings.add(std::move(underlay)); }

void SceneView::show_drawings_of(const SceneView& scene) {
  underlays_->drawings.show_those_of(scene.underlays_->drawings);
  overlays_->drawings.show_those_of(scene.overlays_->drawings);
}

void SceneView::pick_point(Pick pick) { pick_->ask(std::move(pick)); }

std::optional<TipHandle::Eye> SceneView::eye(const std::string& frame) const {
  const auto at = scene::SceneFrames(model_).frame(frame);
  return at ? std::optional(camera_->eye(*at)) : std::nullopt;
}

void SceneView::draw_way(QPainter& painter, const std::string& frame, const std::vector<srf_engine::msgs::Vector3>& points, const QColor& color, double width) const {
  const auto at = scene::SceneFrames(model_).frame(frame);
  if (!at) return;
  const scene::SceneBrush brush(painter, *camera_);
  std::optional<QVector3D> last;
  for (const auto& point : points) {
    const QVector3D now = scene::vector_of(srf_engine::math::apply(*at, point));
    if (last) brush.draw_line(*last, now, color, width);
    last = now;
  }
}

void SceneView::fixed_frame_changed() {
  for (const auto& layer : layers_) layer->keep_only({});
  update();
}

void SceneView::paintEvent(QPaintEvent*) {
  QPainter painter(this);
  painter.setRenderHint(QPainter::Antialiasing, true);
  painter.fillRect(rect(), QColor("#080b10"));
  if (camera_->follow())
    if (const auto body = scene::SceneFrames(model_).body()) camera_->approach(scene::vector_of(*body));
  camera_->aim(size());
  const scene::SceneBrush brush(painter, *camera_);
  const auto apps = displays_->of_several_apps() ? model_.drawn_apps() : std::vector{model_.focus_robot()};
  for (const auto& layer : layers_) {
    layer->keep_only(apps);
    layer->paint(brush, apps);
  }
  for (const auto& tool : tools_) tool->draw(brush);
  for (const auto& text : texts_) text->paint(brush, apps);
  draw_app_readout(painter, model_);
  model_.robot_model().draw_note(painter, rect());
}

void SceneView::ask_tools(bool (scene::SceneTool::*what)(const scene::ScenePointer&), const QMouseEvent& event, const QPoint& by) {
  const scene::ScenePointer pointer{event.position(), by, event.button(), event.buttons(), event.modifiers()};
  for (const auto& tool : tools_)
    if ((tool.get()->*what)(pointer)) return;
}

void SceneView::mousePressEvent(QMouseEvent* event) {
  setFocus(Qt::MouseFocusReason);
  last_mouse_ = event->position().toPoint();
  if (event->button() == Qt::LeftButton)
    for (scene::SceneTool* tool : std::initializer_list<scene::SceneTool*>{arm_, goal_, pose_}) tool->cancel();  // the release of the one before never came: it must not follow the mouse
  ask_tools(&scene::SceneTool::press, *event);
}

void SceneView::mouseMoveEvent(QMouseEvent* event) {
  const QPoint now = event->position().toPoint();
  ask_tools(&scene::SceneTool::move, *event, now - std::exchange(last_mouse_, now));
}

void SceneView::mouseReleaseEvent(QMouseEvent* event) { ask_tools(&scene::SceneTool::release, *event); }

void SceneView::wheelEvent(QWheelEvent* event) {
  camera_->zoom(event->angleDelta().y());
  update();
}

void SceneView::keyPressEvent(QKeyEvent* event) {
  const int code = qwerty_key(event);
  if (event->isAutoRepeat()) return;
  switch (code) {
    case Qt::Key_F:
      set_follow(!follow());
      return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
      if (goal() && goal()->draft && !goal_->dragging() && !arm_->dragging()) emit goal_send_requested();
      return;
    case Qt::Key_C:
    case Qt::Key_R:
      reset_camera();
      return;
    case Qt::Key_Escape:
      if (pick_->asked()) pick_point(nullptr);
      else if (dragging()) cancel_drag();
      else window()->close();
      return;
    case Qt::Key_Delete:
      trail_->clear();
      update();
      return;
    default:
      QWidget::keyPressEvent(event);
      return;
  }
}

void SceneView::focusOutEvent(QFocusEvent*) { cancel_drag(); }

void SceneView::hideEvent(QHideEvent* event) {  // another tab, or the window is gone. In a window that is not the active one no focus is lost then
  QWidget::hideEvent(event);
  cancel_drag();
}

bool SceneView::dragging() const {
  return std::ranges::any_of(tools_, [](const auto& tool) { return tool->dragging(); });
}

void SceneView::cancel_drag() {
  for (const auto& tool : tools_) tool->cancel();
}

}  // namespace srf_viz::qt
