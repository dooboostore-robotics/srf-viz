#include "srf_viz/qt/app_overlays.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>

#include <QPainter>
#include <QPolygonF>
#include <QSettings>

#include "srf_engine/math.hpp"
#include "srf_viz/qt/map_view.hpp"
#include "srf_viz/qt/scene_view.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt {

namespace {

using Snapshot = VizModel::AppSnapshot;

// 로봇마다 다른 색 (이름 해시) — 웹처럼 로봇끼리 구분된다
QColor robot_color(const std::string& name) {
  static const QColor palette[] = {QColor(255, 140, 70), QColor(90, 200, 255), QColor(240, 110, 200),
                                   QColor(250, 215, 90), QColor(140, 230, 120), QColor(180, 150, 255)};
  return palette[std::hash<std::string>{}(name) % (sizeof(palette) / sizeof(palette[0]))];
}

srf_engine::msgs::Point point_of(const srf_engine::msgs::Transform& t, double x, double y) {
  return srf_engine::math::apply(t, srf_engine::msgs::Point{x, y, 0.0});
}

// shortcut: map 프레임 경로만 그린다 (odom 경로는 로봇마다 map→odom 이 달라 건너뛴다), odom 경로를 내는 planner 가 생기면 app.base 처럼 잇는다
bool in_map(const srf_engine::msgs::Path& path) { return path.header.frame_id.empty() || path.header.frame_id == "map"; }

// The names of the Apps, over everything else and one above the other where they would meet (web drawAppTag)
class Tags {
 public:
  explicit Tags(QPainter& painter) : painter_(painter) {
    QFont font = painter.font();
    font.setPixelSize(12);
    font.setBold(true);
    painter_.setFont(font);
  }

  void add(QPointF at, const std::string& name, bool reference) {
    while (std::any_of(placed_.begin(), placed_.end(), [&](const QPointF& tag) { return std::abs(tag.x() - at.x()) < 90 && std::abs(tag.y() - at.y()) < 14; })) at.ry() -= 15;
    placed_.push_back(at);
    const QString text = QString::fromStdString((reference ? "★ " : "") + name);
    const QColor color(reference ? "#7dffb2" : "#eaf2ff");
    painter_.setPen(QPen(color, 2.0));
    painter_.setBrush(QColor(8, 11, 16, 217));
    painter_.drawRect(QRectF(at.x() + 8, at.y() - 25, painter_.fontMetrics().horizontalAdvance(text) + 8, 18));
    painter_.drawText(at + QPointF(12, -12), text);
  }

 private:
  QPainter& painter_;
  std::vector<QPointF> placed_;
};

// 경로 끝 (목표) — 웹 2D 의 목표 원
template <class At>
void draw_goal_circle(QPainter& painter, const Snapshot& app, const At& at, const QColor& color, double radius_px) {
  if (!app.plan || app.plan->poses.empty() || !in_map(*app.plan)) return;
  const auto& goal = app.plan->poses.back().pose.position;
  if (const std::optional<QPointF> point = at(goal.x, goal.y)) {
    painter.setPen(QPen(color, 2.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(*point, radius_px, radius_px);
    painter.drawLine(*point + QPointF(-radius_px * 0.6, -radius_px * 0.6), *point + QPointF(radius_px * 0.6, radius_px * 0.6));
  }
}

template <class At>
void draw_path(QPainter& painter, const std::shared_ptr<const srf_engine::msgs::Path>& path, const At& at, const QPen& pen) {
  if (!path || path->poses.size() < 2 || !in_map(*path)) return;
  QPolygonF line;
  for (const auto& pose : path->poses) {
    if (const std::optional<QPointF> point = at(pose.pose.position.x, pose.pose.position.y)) line << *point;
  }
  painter.setPen(pen);
  painter.setBrush(Qt::NoBrush);
  painter.drawPolyline(line);
}

template <class At>
void draw_scan(QPainter& painter, const Snapshot& app, const At& at, const QColor& color) {
  if (!app.scan || !app.scan_frame) return;
  const auto& scan = *app.scan;
  painter.setPen(Qt::NoPen);
  painter.setBrush(QColor(color.red(), color.green(), color.blue(), 170));
  for (std::size_t i = 0; i < scan.ranges.size(); i += 2) {
    const double r = scan.ranges[i];
    if (!std::isfinite(r) || r < scan.range_min || r > scan.range_max) continue;
    const double angle = scan.angle_min + static_cast<double>(i) * scan.angle_increment;
    const auto p = point_of(*app.scan_frame, r * std::cos(angle), r * std::sin(angle));
    if (const std::optional<QPointF> point = at(p.x, p.y)) painter.drawEllipse(*point, 1.6, 1.6);
  }
}

// TF 프레임의 축 (기준 로봇과 같은 길이 · 색). at(x, y, z)
template <class At>
void draw_frames(QPainter& painter, const Snapshot& app, const At& at, double length, bool up) {
  for (const auto& frame : app.frames) {
    const auto& o = frame.translation;
    const std::optional<QPointF> origin = at(o.x, o.y, o.z);
    if (!origin) continue;
    const auto axis = [&](const srf_engine::msgs::Point& tip, const QColor& color) {
      const auto p = srf_engine::math::apply(frame, tip);
      painter.setPen(QPen(color, 1.2));
      if (const std::optional<QPointF> end = at(p.x, p.y, p.z)) painter.drawLine(*origin, *end);
    };
    axis({length, 0.0, 0.0}, QColor(255, 90, 90, 200));
    axis({0.0, length, 0.0}, QColor(90, 235, 120, 200));
    if (up) axis({0.0, 0.0, length}, QColor(110, 150, 255, 200));
  }
}

// 표시의 열쇠 (도구 줄의 단추) → App 표의 칸
const std::map<std::string, AppOverlays::Layer>& layers_by_key() {
  static const std::map<std::string, AppOverlays::Layer> layers{{"model", AppOverlays::kBody}, {"scan", AppOverlays::kScan}, {"plan", AppOverlays::kPlan}, {"local_plan", AppOverlays::kLocalPlan}, {"trail", AppOverlays::kTrail}, {"axes", AppOverlays::kTf}};
  return layers;
}

// 도구 줄에서 끈 것은 어느 App 의 것도 그리지 않는다. 몸은 남긴다 (이름표가 붙는 자리)
template <class View>
bool switched_on(const View& view, AppOverlays::Layer layer) {
  for (const auto& [key, one] : layers_by_key())
    if (one == layer && layer != AppOverlays::kBody) return view.enabled(key);
  return true;
}

}  // namespace

AppOverlays::AppOverlays(VizModel& model) : model_(model) {}

unsigned AppOverlays::layers(const std::string& app) const {
  const auto found = layers_.find(app);
  if (found != layers_.end()) return found->second;
  const unsigned stored =
      QSettings("srf", "viz").value(QString("robots/%1/drawn").arg(QString::fromStdString(app)), static_cast<unsigned>(kAll)).toUInt();
  layers_[app] = stored;
  return stored;
}

void AppOverlays::choose(const std::string& app, Layer layer, bool on) {
  const unsigned now = on ? layers(app) | layer : layers(app) & ~static_cast<unsigned>(layer);
  layers_[app] = now;
  QSettings("srf", "viz").setValue(QString("robots/%1/drawn").arg(QString::fromStdString(app)), now);
}

void AppOverlays::update_trails(const std::vector<std::string>& names, const std::vector<QPointF>& poses) {
  for (std::size_t i = 0; i < names.size(); ++i) {
    auto& points = trails_[names[i]].points;
    if (points.empty() || std::hypot(points.back().x() - poses[i].x(), points.back().y() - poses[i].y()) > 0.05) {
      points.push_back(poses[i]);
      if (points.size() > 400) points.erase(points.begin());  // 웹 trail 과 비슷한 길이
    }
  }
}

void AppOverlays::install(MapView2D& map_view, SceneView& scene) {
  // the views draw the reference App themselves and ask here for each display
  const auto reference = [this](const std::string& key) {
    const auto layer = layers_by_key().find(key);
    return draws(model_.focus_robot(), layer == layers_by_key().end() ? kShown : layer->second);
  };
  map_view.set_app_draws(reference);
  scene.set_app_draws(reference);
  // 두 화면이 같은 순서로 쓰는 공통 부분: 스냅샷을 읽고 trail 을 늘린다
  const auto collect = [this] {
    auto apps = model_.app_snapshots();
    std::vector<std::string> names;
    std::vector<QPointF> poses;
    for (const auto& app : apps) {
      if (app.base) {
        names.push_back(app.name);
        poses.emplace_back(app.base->translation.x, app.base->translation.y);
      }
    }
    update_trails(names, poses);
    return apps;
  };

  map_view.add_overlay([this, collect, &map_view](QPainter& painter, const std::function<QPointF(double, double)>& to_screen, double) {
    const auto at = [&](double x, double y) { return std::optional<QPointF>(to_screen(x, y)); };
    const std::string focus = model_.focus_robot();
    const auto apps = collect();
    for (const auto& app : apps) {
      const QColor color = robot_color(app.name);
      const auto on = [&](Layer layer) { return draws(app.name, layer) && switched_on(map_view, layer); };
      const bool mine = app.name == focus;
      if (!mine) {  // 대상 로봇의 몸 · scan · 경로는 코어가 그린다
        if (on(kTrail)) {
          QPolygonF line;
          for (const auto& p : trails_[app.name].points) line << to_screen(p.x(), p.y());
          painter.setPen(QPen(QColor(color.red(), color.green(), color.blue(), 120), 1.2));
          painter.drawPolyline(line);
        }
        if (on(kScan)) draw_scan(painter, app, at, color);
        if (on(kPlan)) {
          draw_path(painter, app.plan, at, QPen(color, 2.0));
        }
        if (on(kLocalPlan)) draw_path(painter, app.local_plan, at, QPen(color.lighter(130), 1.2, Qt::DashLine));
        if (on(kTf)) draw_frames(painter, app, [&](double x, double y, double) { return at(x, y); }, 0.16, false);
      }
      if (on(kPlan)) draw_goal_circle(painter, app, at, mine ? QColor(80, 235, 130) : color, 7.0);
      if (app.base && !mine && on(kBody)) {
        const auto& base = *app.base;
        QPolygonF triangle;
        for (const auto& [x, y] : {std::pair{0.27, 0.0}, {-0.14, 0.12}, {-0.14, -0.12}}) {
          const auto p = point_of(base, x, y);
          triangle << to_screen(p.x, p.y);
        }
        painter.setPen(QPen(color.lighter(140), 1.5));
        painter.setBrush(QColor(color.red(), color.green(), color.blue(), 190));
        painter.drawPolygon(triangle);
      }
    }
    if (model_.robot_rows().size() < 2) return;  // one App: nothing to tell apart
    Tags tags(painter);
    for (const auto& app : apps)
      if (app.base && draws(app.name, kShown)) tags.add(to_screen(app.base->translation.x, app.base->translation.y), model_.app_label(app.name), app.name == focus);
  });

  scene.add_overlay([this, collect, &scene](QPainter& painter, const std::function<std::optional<QPointF>(double, double, double)>& project) {
    const auto at = [&](double x, double y) { return project(x, y, 0.02); };
    const std::string focus = model_.focus_robot();
    const auto apps = collect();
    for (const auto& app : apps) {
      const QColor color = robot_color(app.name);
      const auto on = [&](Layer layer) { return draws(app.name, layer) && switched_on(scene, layer); };
      const bool mine = app.name == focus;
      if (!mine) {
        if (on(kTrail)) {
          QPolygonF line;
          for (const auto& p : trails_[app.name].points) {
            if (const auto point = at(p.x(), p.y())) line << *point;
          }
          painter.setPen(QPen(QColor(color.red(), color.green(), color.blue(), 120), 1.2));
          painter.drawPolyline(line);
        }
        if (on(kScan)) draw_scan(painter, app, at, color);
        if (on(kPlan)) draw_path(painter, app.plan, at, QPen(color, 2.0));
        if (on(kTf)) draw_frames(painter, app, project, 0.12, true);
      }
      if (on(kPlan)) draw_goal_circle(painter, app, at, mine ? QColor(80, 235, 130) : color, 6.0);
      if (app.base && !mine && on(kBody)) {  // 바닥 사각 몸 (0.3 m) + 앞 방향
        const auto& base = *app.base;
        QPolygonF body;
        for (const auto& [x, y] : {std::pair{0.18, 0.15}, {0.18, -0.15}, {-0.18, -0.15}, {-0.18, 0.15}}) {
          const auto p = point_of(base, x, y);
          if (const auto point = project(p.x, p.y, base.translation.z + 0.05)) body << *point;
        }
        painter.setPen(QPen(color.lighter(140), 1.5));
        painter.setBrush(QColor(color.red(), color.green(), color.blue(), 150));
        if (body.size() == 4) painter.drawPolygon(body);
        const auto nose = point_of(base, 0.35, 0.0);
        const auto from = project(base.translation.x, base.translation.y, base.translation.z + 0.05);
        const auto to = project(nose.x, nose.y, base.translation.z + 0.05);
        if (from && to) painter.drawLine(*from, *to);
      }
    }
    if (model_.robot_rows().size() < 2) return;
    Tags tags(painter);
    for (const auto& app : apps) {
      if (!app.base || !draws(app.name, kShown)) continue;
      const auto& at = app.base->translation;
      if (const auto top = project(at.x, at.y, at.z + 0.45)) tags.add(*top, model_.app_label(app.name), app.name == focus);
    }
  });
}

}  // namespace srf_viz::qt
