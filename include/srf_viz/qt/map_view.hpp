#pragma once

#include <QPoint>
#include <QPointF>
#include <QWidget>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

#include "srf_viz/qt/viz_model.hpp"

class QPainter;

namespace srf_viz::qt {

namespace drawing {
class Displays;
struct Pointer;
}  // namespace drawing

namespace map {
class GoalLayer;
class Layer;
class MapCamera;
class OverlayLayer;
class PickPoint;
class PoseTool;
class Tool;
class WaypointsLayer;
}  // namespace map

// 지도를 위에서 본 2D 화면: 로봇 · 스캔 · 경로를 겹쳐 그린다. 고른 App 마다 자기 것을, 같은 코드로 (AppScope).
// 그리는 것은 층 (map/layers), 마우스가 하는 일은 도구 (map/tools) 이고 여기서는 둘의 차례를 정하고 Qt 의 이벤트를 넘긴다
class MapView2D final : public QWidget {
  Q_OBJECT

 public:
  explicit MapView2D(VizModel& model, QWidget* parent = nullptr);
  ~MapView2D() override;

  void fit_map();
  void set_follow(bool follow);  // the reference App stays in the middle (F). Dragging the map ends it
  [[nodiscard]] bool follow() const;
  void set_tool(const std::string& tool);
  void set_waypoints(const std::vector<std::tuple<double, double, double>>& waypoints);
  void set_goal(std::optional<std::tuple<double, double, double>> goal);  // 보낸 주행 목표 (map 좌표 x · y · yaw)
  // the same keys as SceneView: grid · model · axes · scan · global_costmap · local_costmap
  void set_enabled(const std::string& key, bool on);
  [[nodiscard]] bool enabled(const std::string& key) const;
  [[nodiscard]] bool draws(const std::string& key) const;  // switched on, and drawn of the App of the AppScope (else the reference)
  void set_app_draws(std::function<bool(const std::string& key)> draws);  // which displays of that App are drawn
  [[nodiscard]] std::string tool() const { return tool_; }

  // 플러그인 그림 (웹 host.addOverlay 의 2D 쪽): 지도 · 로봇 위에 그린다. at(x, y) = map 좌표 → 화면 점, zoom = 1 m 의 화면 px
  using Overlay = std::function<void(QPainter& painter, const std::function<QPointF(double, double)>& at, double zoom)>;
  void add_overlay(Overlay overlay);
  void set_names(Overlay names);  // the names of the Apps, over everything else
  // 지도 한 점 찍기 (웹 마커 "지도 클릭으로 찍기"): 다음 왼쪽 클릭의 map 좌표를 한 번 넘긴다. Esc · 새 pick 이면 취소 (nullopt)
  using Pick = std::function<void(std::optional<QPointF> map_point)>;
  void pick_point(Pick pick);

 signals:
  void follow_changed(bool follow);
  void tool_changed(QString tool);
  void tool_pose(double x, double y, double yaw);

 protected:
  void paintEvent(QPaintEvent* event) override;
  void resizeEvent(QResizeEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;
  void wheelEvent(QWheelEvent* event) override;
  void keyPressEvent(QKeyEvent* event) override;
  void focusOutEvent(QFocusEvent* event) override;
  void hideEvent(QHideEvent* event) override;

 private:
  void add_layers();
  void add_tools();
  [[nodiscard]] bool dragging() const;
  void cancel_drag();
  void ask_tools(bool (map::Tool::*what)(const drawing::Pointer&), const QMouseEvent& event, const QPoint& by = {});

  VizModel& model_;
  std::unique_ptr<map::MapCamera> camera_;
  std::unique_ptr<drawing::Displays> displays_;
  QPoint last_mouse_;
  std::optional<QPointF> cursor_;  // where the mouse was last, on the map
  std::string tool_;

  std::vector<std::unique_ptr<map::Tool>> tools_;  // the first is asked first
  map::PickPoint* pick_ = nullptr;
  map::PoseTool* pose_ = nullptr;

  std::vector<std::unique_ptr<map::Layer>> layers_;  // the last lies on top
  map::WaypointsLayer* waypoints_ = nullptr;
  map::GoalLayer* goal_ = nullptr;
  map::OverlayLayer* overlays_ = nullptr;
};

}  // namespace srf_viz::qt
