#pragma once

#include <QImage>
#include <deque>
#include <QPoint>
#include <QPointF>
#include <QWidget>

#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "srf_viz/qt/viz_model.hpp"

class QPainter;

namespace srf_viz::qt {

// RViz의 Map display처럼 OccupancyGrid를 위에서 본 2D 이미지로 그린다.
// 로봇/스캔/경로를 겹쳐 그린다. 고른 App 마다 자기 것을, 같은 코드로 (AppScope).
class MapView2D final : public QWidget {
  Q_OBJECT

 public:
  explicit MapView2D(VizModel& model, QWidget* parent = nullptr);

  void fit_map();
  void set_follow(bool follow);  // the reference App stays in the middle (F). Dragging the map ends it
  [[nodiscard]] bool follow() const { return follow_; }
  void set_tool(const std::string& tool);
  void set_waypoints(const std::vector<std::tuple<double, double, double>>& waypoints);
  void set_goal(std::optional<std::tuple<double, double, double>> goal);  // 보낸 주행 목표 (map 좌표 x · y · yaw): 십자 + 도착 방향 화살표
  // the same keys as SceneView: grid · model · axes · scan · global_costmap · local_costmap
  void set_enabled(const std::string& key, bool on);
  [[nodiscard]] bool enabled(const std::string& key) const { return off_.count(key) == 0; }
  [[nodiscard]] bool draws(const std::string& key) const { return enabled(key) && (!app_draws_ || app_draws_(key)); }  // switched on, and drawn of the App of the AppScope (else the reference)
  void set_app_draws(std::function<bool(const std::string& key)> draws) { app_draws_ = std::move(draws); }  // which displays of that App are drawn
  [[nodiscard]] std::string tool() const { return tool_; }

  // 플러그인 그림 (웹 host.addOverlay 의 2D 쪽): 지도 · 로봇 위에 그린다. at(x, y) = map 좌표 → 화면 점, zoom = 1 m 의 화면 px
  using Overlay = std::function<void(QPainter& painter, const std::function<QPointF(double, double)>& at, double zoom)>;
  void add_overlay(Overlay overlay);
  void set_names(Overlay names) { names_ = std::move(names); }  // the names of the Apps, over everything else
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

 private:
  using Grid = std::shared_ptr<const srf_engine::msgs::OccupancyGrid>;
  struct GridImage {
    Grid grid;  // what the image shows
    QImage image;
  };
  struct AppPaint {  // what is kept of each App between two pictures
    GridImage map, global_costmap, local_costmap;
    std::deque<std::pair<double, double>> trail;
  };

  void follow_new_map();
  void draw_grid(QPainter& painter, const Grid& grid, GridImage& kept, QColor (*color)(int value)) const;
  [[nodiscard]] QPointF to_screen(double x, double y) const;
  [[nodiscard]] QPointF to_map(const QPointF& screen) const;
  void draw_arrow(QPainter& painter, const QPointF& start, double angle, double length, const QColor& color) const;

  VizModel& model_;
  Grid map_;  // of the reference: the view is measured from its corner
  std::map<std::string, AppPaint> apps_;
  GridImage floor_;  // the one map for all the Apps (VizModel::floor_map)
  double origin_x_ = 0.0;
  double origin_y_ = 0.0;
  double zoom_ = 50.0;
  double offset_x_ = 0.0;  // map origin.x가 놓이는 화면 x
  double offset_y_ = 0.0;  // map origin.y가 놓이는 화면 y (아래쪽)
  bool follow_ = true;
  bool dragging_ = false;
  bool fitted_once_ = false;
  QPoint last_mouse_;
  std::string tool_;
  bool tool_dragging_ = false;
  QPointF tool_start_map_;
  QPointF tool_current_map_;
  QPointF cursor_map_;  // 정보 줄의 커서 좌표
  bool has_cursor_ = false;
  std::vector<std::tuple<double, double, double>> waypoints_;
  std::optional<std::tuple<double, double, double>> goal_;
  std::set<std::string> off_{"global_costmap", "local_costmap"};  // until chosen, as in the web
  std::function<bool(const std::string&)> app_draws_;
  bool centred_ = false;  // without a map: the origin was put in the middle of the shown view
  std::vector<Overlay> overlays_;
  Overlay names_;
  Pick pick_;
};

}  // namespace srf_viz::qt
