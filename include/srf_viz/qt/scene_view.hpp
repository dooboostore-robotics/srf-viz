#pragma once

#include <QMatrix4x4>
#include <QPoint>
#include <QPointF>
#include <QVector3D>
#include <QWidget>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

#include "srf_engine/msgs.hpp"
#include "srf_viz/qt/robot_model.hpp"
#include "srf_viz/qt/scene/arm_preview.hpp"
#include "srf_viz/qt/scene/ghost.hpp"
#include "srf_viz/qt/scene/goal_marker.hpp"
#include "srf_viz/qt/tip_handle.hpp"
#include "srf_viz/qt/viz_model.hpp"

class QFocusEvent;
class QKeyEvent;
class QMouseEvent;
class QPainter;
class QWheelEvent;

namespace srf_viz::qt {

class PartPainter;

namespace drawing {
struct Pointer;
}

namespace scene {
class ArmTarget;
class GhostLayer;
class GoalTool;
class OverlayLayer;
class PickPoint;
class PoseTool;
class SceneCamera;
class SceneDisplays;
class SceneLayer;
class SceneTool;
class TrailLayer;
class UnderlayLayer;
class WaypointsLayer;
}  // namespace scene

// rviz 같은 3D 장면: QPainter로 투영해 그린다 (OpenGL 없이 CPU/래스터). 토픽만 읽는다.
// 그리는 것은 층 (scene/layers), 마우스가 하는 일은 도구 (scene/tools) 이고 여기서는 둘의 차례를 정하고 Qt 의 이벤트를 넘긴다
class SceneView : public QWidget {
  Q_OBJECT

 public:
  explicit SceneView(VizModel& model, QWidget* parent = nullptr);
  ~SceneView() override;
  // 3D 겹침 토글 (Visual · Collision · Axes …) — 창이 가운데 탭 줄 아래 도구 줄에 둔다

  void set_enabled(const std::string& key, bool value);
  [[nodiscard]] bool enabled(const std::string& key) const;
  void set_follow(bool follow);
  [[nodiscard]] bool follow() const;
  void set_camera_distance(double distance);
  void set_point_scale(double scale);  // how big the points of clouds are, 1 = as they are
  [[nodiscard]] double point_scale() const;
  void set_tool(const std::string& tool);
  void set_waypoints(const std::vector<std::tuple<double, double, double>>& waypoints);
  using GoalMarker = qt::GoalMarker;
  void set_goal(std::optional<GoalMarker> goal);
  [[nodiscard]] const std::optional<GoalMarker>& goal() const;
  [[nodiscard]] std::string tool() const { return tool_; }
  void reset_camera();
  // for a view that a plugin owns: where it looks from at first and after "Reset": the angles of the eye around the target (rad) and how far it is (m). It does not follow the robot
  void look_from(double yaw, double pitch, double distance, const QVector3D& target);
  using Ghost = qt::Ghost;
  void set_ghosts(std::vector<Ghost> ghosts);
  [[nodiscard]] std::optional<TipHandle::Eye> eye(const std::string& frame) const;  // none = where that frame is is not known
  void draw_way(QPainter& painter, const std::string& frame, const std::vector<srf_engine::msgs::Vector3>& points, const QColor& color, double width) const;  // a line through points of this frame
  void fixed_frame_changed();
  [[nodiscard]] bool draws(const std::string& key) const;  // switched on, and drawn of the App of the AppScope (else the reference)
  void set_app_draws(std::function<bool(const std::string& key)> draws);  // which displays of that App are drawn
  void set_arm_preview(ArmPreview preview);
  void clear_arm_preview();
  void let_go();  // the handle is another arm's now
  void set_moveit_interactive(bool enabled);  // the target is a handle to drag (TipHandle)

  // 플러그인 그림 (웹 host.addOverlay 의 3D 쪽): at(x, y, z) = map 좌표 → 화면 점 (카메라 뒤 · TF 없음이면 nullopt)
  using Overlay = std::function<void(QPainter& painter, const std::function<std::optional<QPointF>(double, double, double)>& at)>;
  void add_overlay(Overlay overlay);
  void set_names(Overlay names);  // the names of the Apps, over everything else
  // 지도처럼 화면을 덮는 그림: 바닥 지도 바로 위 · 경로와 로봇 아래에 그린다. map_to_clip = 지도 좌표 → OpenGL 클립 좌표
  using Underlay = std::function<void(QPainter& painter, const QMatrix4x4& map_to_clip)>;
  void add_underlay(Underlay underlay);
  // 다른 장면에 플러그인이 더한 그림 (3D 지도 · 카메라 점 …) 을 이 장면에도 그린다: 자기 탭에 SceneView 를 둔 플러그인이 host.scene() 을 준다
  void show_drawings_of(const SceneView& scene);
  // 바닥 한 점 찍기: 다음 왼쪽 클릭이 닿은 바닥의 map 좌표를 한 번 넘긴다. Esc · 새 pick 이면 취소 (nullopt)
  using Pick = std::function<void(std::optional<QPointF> map_point)>;
  void pick_point(Pick pick);

 signals:
  void follow_changed(bool follow);
  void tool_changed(QString tool);
  void tool_pose(double x, double y, double yaw);
  void goal_draft_changed();
  void goal_send_requested();
  void moveit_target_dragged(const srf_engine::msgs::Transform& target, bool turned);  // base_link. Also once when it is taken hold of, before it moves
  void moveit_grip_dragged(double open);                                  // m
  void moveit_drag_finished();
  void moveit_drag_cancelled();  // Esc, or the window was left: the target is the one before the drag

 protected:
  void paintEvent(QPaintEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;
  void wheelEvent(QWheelEvent* event) override;
  void keyPressEvent(QKeyEvent* event) override;
  void focusOutEvent(QFocusEvent* event) override;
  void hideEvent(QHideEvent* event) override;

 private:
  [[nodiscard]] bool dragging() const;
  void cancel_drag();
  void add_layers();
  void add_tools();
  void ask_tools(bool (scene::SceneTool::*what)(const drawing::Pointer&), const QMouseEvent& event, const QPoint& by = {});

  VizModel& model_;
  std::unique_ptr<scene::SceneCamera> camera_;
  std::unique_ptr<scene::SceneDisplays> displays_;
  std::unique_ptr<PartPainter> parts_;
  QPoint last_mouse_;
  std::string tool_;

  std::vector<std::unique_ptr<scene::SceneTool>> tools_;  // the first is asked first
  scene::PickPoint* pick_ = nullptr;
  scene::ArmTarget* arm_ = nullptr;
  scene::GoalTool* goal_ = nullptr;
  scene::PoseTool* pose_ = nullptr;

  std::vector<std::unique_ptr<scene::SceneLayer>> layers_;  // the last lies on top
  std::vector<std::unique_ptr<scene::SceneLayer>> texts_;   // over the layers and what the tools draw
  scene::UnderlayLayer* underlays_ = nullptr;
  scene::TrailLayer* trail_ = nullptr;
  scene::GhostLayer* ghosts_ = nullptr;
  scene::WaypointsLayer* waypoints_ = nullptr;
  scene::OverlayLayer* overlays_ = nullptr;
};

}  // namespace srf_viz::qt
