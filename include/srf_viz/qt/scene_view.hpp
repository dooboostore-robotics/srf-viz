#pragma once

#include <QElapsedTimer>
#include <QImage>
#include <QMatrix4x4>
#include <QHash>
#include <QPointF>
#include <QSet>
#include <QTimer>
#include <QVector3D>
#include <QWidget>

#include <array>
#include <functional>
#include <cstdint>
#include <deque>
#include <tuple>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "srf_engine/msgs.hpp"
#include "srf_engine/urdf.hpp"
#include "srf_viz/qt/viz_model.hpp"

class QFocusEvent;
class QKeyEvent;
class QMouseEvent;
class QPainter;
class QResizeEvent;
class QToolBar;
class QWheelEvent;

namespace srf_viz::qt {

// MoveIt-lite 미리보기. 좌표는 모두 base_link 기준이며, 그릴 때 fixed_frame으로 변환한다.
struct ArmPreview {
  bool active = false;
  std::vector<srf_engine::msgs::Transform> links;  // link1..link5 (URDF 체인 순서)
  srf_engine::msgs::Vector3 tcp{};
  std::vector<srf_engine::msgs::Vector3> tcp_path;
  std::optional<srf_engine::msgs::Transform> target;  // 목표 TCP 프레임
};

// rviz 같은 3D 장면: QPainter로 투영해 그린다 (OpenGL 없이 CPU/래스터). 토픽만 읽는다.
class SceneView : public QWidget {
  Q_OBJECT

 public:
  explicit SceneView(VizModel& model, QWidget* parent = nullptr);
  // 3D 겹침 토글 (Visual · Collision · Axes …) — 창이 가운데 탭 줄 아래 도구 줄에 둔다
  [[nodiscard]] QToolBar* view_tools() const { return view_tools_; }

  void set_enabled(const std::string& key, bool value);
  [[nodiscard]] bool enabled(const std::string& key) const;
  void set_follow(bool follow);
  [[nodiscard]] bool follow() const { return follow_; }
  void set_camera_distance(double distance);
  void set_teleop_scale(double scale);
  void set_teleop_key(int key, bool pressed);
  void clear_teleop_keys();
  [[nodiscard]] double teleop_scale() const { return teleop_scale_; }
  void set_tool(const std::string& tool);
  void set_waypoints(const std::vector<std::tuple<double, double, double>>& waypoints);
  // 주행 목표 표식 (map 좌표, 높이 · 방향 포함). draft = 3D 에서 놓기만 하고 아직 안 보낸 목표:
  //   goal 도구로 누르고 끌기 = 로봇의 지금 높이에 놓기 + 방향, 표식 끌기 = 옮기기 (Shift 높이 · Ctrl 방향), Enter = goal_send_requested
  struct GoalMarker {
    double x = 0.0, y = 0.0, z = 0.0, yaw = 0.0;
    bool draft = false;
  };
  void set_goal(std::optional<GoalMarker> goal);
  [[nodiscard]] const std::optional<GoalMarker>& goal() const { return goal_; }
  [[nodiscard]] std::string tool() const { return tool_; }
  void reset_camera();
  void fixed_frame_changed();
  void set_arm_preview(ArmPreview preview);
  void clear_arm_preview();
  void set_moveit_interactive(bool enabled) { moveit_interactive_ = enabled; }
  void set_teleop_enabled(bool enabled);
  [[nodiscard]] QString help_text() const;

  // 플러그인 그림 (웹 host.addOverlay 의 3D 쪽): at(x, y, z) = map 좌표 → 화면 점 (카메라 뒤 · TF 없음이면 nullopt)
  using Overlay = std::function<void(QPainter& painter, const std::function<std::optional<QPointF>(double, double, double)>& at)>;
  void add_overlay(Overlay overlay);
  // 지도처럼 화면을 덮는 그림: 바닥 지도 바로 위 · 경로와 로봇 아래에 그린다. map_to_clip = 지도 좌표 → OpenGL 클립 좌표
  using Underlay = std::function<void(QPainter& painter, const QMatrix4x4& map_to_clip)>;
  void add_underlay(Underlay underlay);
  // 바닥 한 점 찍기: 다음 왼쪽 클릭이 닿은 바닥의 map 좌표를 한 번 넘긴다. Esc · 새 pick 이면 취소 (nullopt)
  using Pick = std::function<void(std::optional<QPointF> map_point)>;
  void pick_point(Pick pick);

 signals:
  void follow_changed(bool follow);
  void teleop_scale_changed(double scale);
  void tool_changed(QString tool);
  void tool_pose(double x, double y, double yaw);
  void goal_draft_changed();
  void goal_send_requested();
  void moveit_target_dragged(double x, double y, double z);
  void moveit_pitch_dragged(double degrees);
  void moveit_drag_finished();

 protected:
  void paintEvent(QPaintEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;
  void wheelEvent(QWheelEvent* event) override;
  void keyPressEvent(QKeyEvent* event) override;
  void keyReleaseEvent(QKeyEvent* event) override;
  void focusOutEvent(QFocusEvent* event) override;
  void leaveEvent(QEvent* event) override;

 private:
  struct Camera {
    double yaw = -1.0;
    double pitch = 1.0;
    double distance = 7.0;
    QVector3D target{0.0F, 0.0F, 0.1F};
  };
  struct Projected {
    QPointF point;
    bool visible = false;
  };

  void update_camera();
  void publish_teleop();
  void compute_matrix();
  [[nodiscard]] Projected project(const QVector3D& point) const;
  [[nodiscard]] std::optional<QVector3D> screen_to_plane(const QPoint& point, float z) const;
  [[nodiscard]] std::optional<QVector3D> screen_to_ground(const QPoint& point) const;
  [[nodiscard]] std::optional<srf_engine::msgs::PoseStamped> robot_pose() const;
  [[nodiscard]] std::optional<QVector3D> robot_position() const;
  [[nodiscard]] srf_engine::msgs::Transform link_transform(const std::string& frame) const;

  void draw_grid(QPainter& painter) const;
  void draw_axes(QPainter& painter) const;
  void draw_joint_axes(QPainter& painter) const;
  void draw_map(QPainter& painter) const;
  void draw_grid_image(QPainter& painter, const srf_engine::msgs::OccupancyGrid& grid, const QImage& image) const;
  void draw_costmap(QPainter& painter, const std::shared_ptr<const srf_engine::msgs::OccupancyGrid>& grid, QImage& image,
                    std::shared_ptr<const srf_engine::msgs::OccupancyGrid>& cache, const char* label) const;
  void draw_robot(QPainter& painter);
  [[nodiscard]] std::optional<std::string> resolve_mesh_path(const std::string& filename) const;
  const std::vector<std::array<QVector3D, 3>>* load_mesh(const srf_engine::UrdfGeometry& geometry);
  void draw_scan(QPainter& painter) const;
  void draw_imu(QPainter& painter) const;
  void draw_odometry_arrows(QPainter& painter) const;
  void draw_path(QPainter& painter, const std::shared_ptr<const srf_engine::msgs::Path>& path, const QColor& color) const;
  void draw_trail(QPainter& painter);
  void draw_logs(QPainter& painter) const;
  void draw_hud(QPainter& painter) const;
  void draw_tool_preview(QPainter& painter) const;
  void draw_waypoints(QPainter& painter) const;
  void draw_goal(QPainter& painter) const;
  [[nodiscard]] std::optional<srf_engine::msgs::Transform> map_in_fixed() const;
  struct VoxelCache {  // 받은 장마다 한 번 푼 점 · 색
    std::shared_ptr<const srf_engine::msgs::PointCloud2> cloud;
    std::vector<std::array<float, 3>> points;
    std::vector<std::array<std::uint8_t, 3>> colors;
  };
  void draw_voxels(QPainter& painter, const std::shared_ptr<const srf_engine::msgs::PointCloud2>& cloud, VoxelCache& cache) const;
  void draw_arm_preview(QPainter& painter) const;

  void draw_line(QPainter& painter, const QVector3D& a, const QVector3D& b, const QColor& color,
                 double width = 1.0) const;
  void draw_face(QPainter& painter, const std::vector<QVector3D>& points, const QColor& fill,
                 const QColor& outline) const;
  void draw_box(QPainter& painter, const srf_engine::msgs::Transform& transform, const std::array<double, 3>& size,
                const QColor& fill, const QColor& outline) const;
  void draw_cylinder(QPainter& painter, const srf_engine::msgs::Transform& transform, double radius, double length,
                     const QColor& fill, const QColor& outline) const;
  void draw_yaw_arrow(QPainter& painter, const QVector3D& origin, const srf_engine::msgs::Quaternion& orientation,
                      double length, const QColor& color) const;
  void draw_label(QPainter& painter, const QVector3D& position, const QString& text, const QColor& color) const;

  VizModel& model_;
  Camera camera_;
  QMatrix4x4 matrix_;
  QToolBar* view_tools_ = nullptr;
  int view_width_ = 1;
  int view_height_ = 1;
  std::map<std::string, bool> enabled_;
  QPoint last_mouse_;
  bool orbiting_ = false;
  bool panning_ = false;
  QSet<int> keys_;
  QHash<int, int> key_codes_;
  bool follow_ = true;
  QVector3D follow_target_{0.0F, 0.0F, 0.1F};
  std::deque<QVector3D> trail_;
  std::string trail_robot_;  // 보는 로봇이 바뀌면 지나온 길을 새로 시작한다
  std::unique_ptr<srf_engine::UrdfRobot> robot_;
  std::string robot_source_;
  std::map<std::string, std::vector<std::array<QVector3D, 3>>> mesh_cache_;
  mutable QImage map_image_;
  mutable QImage global_costmap_image_;
  mutable QImage local_costmap_image_;
  mutable std::shared_ptr<const srf_engine::msgs::OccupancyGrid> map_cached_;
  mutable std::shared_ptr<const srf_engine::msgs::OccupancyGrid> global_costmap_cached_;
  mutable std::shared_ptr<const srf_engine::msgs::OccupancyGrid> local_costmap_cached_;
  QElapsedTimer fps_clock_;
  int frame_count_ = 0;
  double fps_ = 0.0;
  double teleop_scale_ = 1.0;
  std::string tool_;
  std::vector<std::tuple<double, double, double>> waypoints_;
  std::optional<GoalMarker> goal_;
  char goal_drag_ = 0;  // 표식을 끄는 중: 'p' 자리 · 'z' 높이 · 'y' 방향
  mutable VoxelCache global_voxels_;
  mutable VoxelCache local_voxels_;
  ArmPreview arm_preview_;
  bool moveit_interactive_ = false;
  bool moveit_dragging_ = false;
  bool teleop_enabled_ = true;
  bool tool_dragging_ = false;
  QPoint tool_start_;
  std::optional<QVector3D> tool_start_ground_;
  std::optional<QVector3D> tool_current_ground_;
  double last_linear_ = 0.0;
  double last_angular_ = 0.0;
  QTimer* teleop_timer_ = nullptr;
  std::vector<Overlay> overlays_;
  std::vector<Underlay> underlays_;
  Pick pick_;
};

}  // namespace srf_viz::qt
