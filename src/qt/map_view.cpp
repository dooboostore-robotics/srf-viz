#include "srf_viz/qt/map_view.hpp"

#include "app_readout.hpp"

#include <QFocusEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPolygonF>
#include <QPainter>
#include <QResizeEvent>
#include <QWheelEvent>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cmath>
#include <exception>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "srf_engine/math.hpp"
#include "srf_viz/qt/costmap_color.hpp"
#include "srf_viz/qt/key_bindings.hpp"
#include "srf_viz/qt/robot_model.hpp"
#include "srf_tf/buffer.hpp"

namespace srf_viz::qt {

MapView2D::MapView2D(VizModel& model, QWidget* parent) : QWidget(parent), model_(model) {
  setMinimumSize(180, 150);
  setMouseTracking(true);
  setFocusPolicy(Qt::StrongFocus);
  setAttribute(Qt::WA_InputMethodEnabled, false);
}

void MapView2D::resizeEvent(QResizeEvent* event) {
  QWidget::resizeEvent(event);
  if (!fitted_once_) {
    fit_map();
  }
}

void MapView2D::set_tool(const std::string& tool) {
  tool_ = (tool == "initialpose" || tool == "goal" || tool == "multi") ? tool : std::string{};
  tool_dragging_ = false;
  emit tool_changed(QString::fromStdString(tool_));
  update();
}

void MapView2D::add_overlay(Overlay overlay) {
  if (overlay) overlays_.push_back(std::move(overlay));
}

void MapView2D::pick_point(Pick pick) {
  if (pick_) std::exchange(pick_, nullptr)(std::nullopt);
  pick_ = std::move(pick);
  setCursor(pick_ ? Qt::CrossCursor : Qt::ArrowCursor);
}

void MapView2D::set_waypoints(const std::vector<std::tuple<double, double, double>>& waypoints) {
  waypoints_ = waypoints;
  update();
}

void MapView2D::set_goal(std::optional<std::tuple<double, double, double>> goal) {
  goal_ = goal;
  update();
}

void MapView2D::set_enabled(const std::string& key, bool on) {
  if (on) off_.erase(key);
  else off_.insert(key);
  update();
}

void MapView2D::draw_arrow(QPainter& painter, const QPointF& start, double angle, double length, const QColor& color) const {
  const QPointF end(start.x() + std::cos(angle) * length, start.y() - std::sin(angle) * length);
  painter.setPen(QPen(color, 2.0));
  painter.drawLine(start, end);
  const double head = std::min(0.04 * zoom_, 0.18 * length);
  const double a1 = angle + 2.6;
  const double a2 = angle - 2.6;
  painter.drawLine(end, QPointF(end.x() + std::cos(a1) * head, end.y() - std::sin(a1) * head));
  painter.drawLine(end, QPointF(end.x() + std::cos(a2) * head, end.y() - std::sin(a2) * head));
}

void MapView2D::set_follow(bool follow) {
  if (follow_ == follow) return;
  follow_ = follow;
  update();
  emit follow_changed(follow_);
}

void MapView2D::fit_map() {
  const auto map = model_.map();
  if (!map || map->info.width == 0 || map->info.height == 0 || map->info.resolution <= 0.0) {  // no map: the origin in the middle, as in the web
    zoom_ = 60.0;
    offset_x_ = width() / 2.0 + origin_x_ * zoom_;
    offset_y_ = height() / 2.0 - origin_y_ * zoom_;
    centred_ = isVisible();
    update();
    return;
  }
  const double width_m = map->info.width * map->info.resolution;
  const double height_m = map->info.height * map->info.resolution;
  if (width_m <= 0.0 || height_m <= 0.0) {
    return;
  }
  const double margin = 32.0;
  zoom_ = std::min((static_cast<double>(width()) - margin) / width_m,
                   (static_cast<double>(height()) - margin) / height_m);
  if (!(zoom_ > 0.0)) {
    zoom_ = 20.0;
  }
  offset_x_ = (static_cast<double>(width()) - width_m * zoom_) / 2.0;
  offset_y_ = (static_cast<double>(height()) + height_m * zoom_) / 2.0;
  fitted_once_ = isVisible();  // 숨은 탭에서 맞추면 크기가 틀리다 — 보일 때 (resize) 다시 맞춘다
  update();
}

void MapView2D::follow_new_map() {
  const auto map = model_.map();
  if (map == map_) return;
  map_ = map;
  if (!map || map->info.width == 0 || map->info.height == 0) return;
  origin_x_ = map->info.origin.position.x;
  origin_y_ = map->info.origin.position.y;
  if (!fitted_once_) fit_map();
}

namespace {

QColor map_color(int value) {
  if (value < 0) return QColor(0, 0, 0, 0);  // the unknown stays the background, as in the web
  return value >= 65 ? QColor(28, 34, 44) : QColor(150, 160, 172);
}

}  // namespace

void MapView2D::draw_grid(QPainter& painter, const Grid& grid, GridImage& kept, QColor (*color)(int value)) const {
  if (!grid || grid->info.width == 0 || grid->info.height == 0 ||
      grid->data.size() != static_cast<std::size_t>(grid->info.width) * grid->info.height) {
    return;
  }
  if (!grid->header.frame_id.empty() && grid->header.frame_id != "map") {
    return;
  }
  if (grid != kept.grid) {
    const int width = static_cast<int>(grid->info.width);
    const int height = static_cast<int>(grid->info.height);
    kept.image = QImage(width, height, QImage::Format_ARGB32);
    kept.image.fill(Qt::transparent);
    for (int y = 0; y < height; ++y) {
      for (int x = 0; x < width; ++x) {
        const QColor cell = color(grid->data[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)]);
        if (cell.alpha() != 0) kept.image.setPixelColor(x, height - 1 - y, cell);
      }
    }
    kept.grid = grid;
  }
  const double x0 = grid->info.origin.position.x;
  const double y0 = grid->info.origin.position.y;
  const double x1 = x0 + static_cast<double>(grid->info.width) * grid->info.resolution;
  const double y1 = y0 + static_cast<double>(grid->info.height) * grid->info.resolution;
  painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
  painter.drawImage(QRectF(to_screen(x0, y1), to_screen(x1, y0)), kept.image);
}

QPointF MapView2D::to_screen(double x, double y) const {
  return {offset_x_ + (x - origin_x_) * zoom_, offset_y_ - (y - origin_y_) * zoom_};
}

QPointF MapView2D::to_map(const QPointF& screen) const {
  return {origin_x_ + (screen.x() - offset_x_) / zoom_, origin_y_ + (offset_y_ - screen.y()) / zoom_};
}

void MapView2D::paintEvent(QPaintEvent* event) {
  (void)event;
  QPainter painter(this);
  painter.fillRect(rect(), QColor("#080b10"));
  follow_new_map();
  if (!map_ && !centred_) fit_map();
  if (follow_ && !dragging_ && !tool_dragging_) {  // a goal keeps the direction that was drawn
    for (const char* body : {"base_footprint", "base_link"}) {
      if (!model_.tf_buffer().can_transform("map", body)) continue;
      const auto at = model_.tf_buffer().lookup_transform("map", body).transform.translation;
      const QPointF off = (QPointF(width() / 2.0, height() / 2.0) - to_screen(at.x, at.y)) * 0.15;
      offset_x_ += off.x(), offset_y_ += off.y();
      break;
    }
  }
  const auto names = model_.drawn_apps();
  std::erase_if(apps_, [&](const auto& app) { return std::find(names.begin(), names.end(), app.first) == names.end(); });
  // one display after the other, each of every App: no map lies over the robot of another App
  const auto each = [&](const char* key, const auto& draw) {
    for (const auto& name : names) {
      const AppScope scope(name);
      if (draws(key)) draw(apps_[name]);
    }
  };
  const auto map_now = [&] {  // idle이면 옛 지도 숨김
    const auto slam = model_.slam_status();
    return !slam || slam->data != "idle" ? model_.map() : nullptr;
  };
  if (const auto& floor = model_.floor_map(); !floor) {
    each("map", [&](AppPaint& app) { draw_grid(painter, map_now(), app.map, map_color); });
  } else if (enabled("map")) {
    const AppScope scope(floor->app);
    draw_grid(painter, floor->app.empty() ? floor->grid : map_now(), floor_, map_color);
  }
  painter.setBrush(Qt::NoBrush);
  if (enabled("grid")) {  // 1 m, over the whole view
    painter.setPen(QPen(QColor(70, 80, 95, 85), 1.0));
    const double step = zoom_ < 15.0 ? 5.0 : zoom_ > 120.0 ? 0.5 : 1.0;
    const QPointF from = to_map(QPointF(0, height())), to = to_map(QPointF(width(), 0));
    for (double x = std::ceil(from.x() / step) * step; x <= to.x(); x += step) painter.drawLine(QPointF(to_screen(x, 0).x(), 0), QPointF(to_screen(x, 0).x(), height()));
    for (double y = std::ceil(from.y() / step) * step; y <= to.y(); y += step) painter.drawLine(QPointF(0, to_screen(0, y).y()), QPointF(width(), to_screen(0, y).y()));
  }

  painter.setOpacity(0.55);  // the map shows through
  each("global_costmap", [&](AppPaint& app) { draw_grid(painter, model_.global_costmap(), app.global_costmap, costmap_color); });
  painter.setOpacity(0.6);
  each("local_costmap", [&](AppPaint& app) { draw_grid(painter, model_.local_costmap(), app.local_costmap, costmap_color); });
  painter.setOpacity(1.0);

  const auto tf = [&](const std::string& target_frame, const std::string& source_frame) -> std::optional<srf_engine::msgs::TransformStamped> {
    try {
      return model_.tf_buffer().lookup_transform(target_frame, source_frame);
    } catch (const srf_tf::TransformException&) {
      return std::nullopt;
    }
  };

  // TF 프레임 축 (map 기준, RViz TF display처럼)
  each("axes", [&](AppPaint&) {
    painter.save();
    QFont tf_font("Menlo");
    tf_font.setPixelSize(10);
    painter.setFont(tf_font);
    for (const auto& frame : model_.tf_buffer().all_frames()) {
      const auto transform = tf("map", frame);
      if (!transform) {
        continue;
      }
      const double x = transform->transform.translation.x;
      const double y = transform->transform.translation.y;
      const double yaw = srf_engine::math::yaw_of(transform->transform.rotation);
      const QPointF origin = to_screen(x, y);
      if (origin.x() < -20.0 || origin.y() < -20.0 || origin.x() > width() + 20.0 || origin.y() > height() + 20.0) {
        continue;
      }
      const double length = 0.16;
      painter.setPen(QPen(QColor(255, 90, 90, 220), 1.6));
      painter.drawLine(origin, to_screen(x + std::cos(yaw) * length, y + std::sin(yaw) * length));
      painter.setPen(QPen(QColor(90, 235, 120, 220), 1.6));
      painter.drawLine(origin, to_screen(x + std::cos(yaw + 1.5707963) * length,
                                        y + std::sin(yaw + 1.5707963) * length));
      if (frame == "map" || frame == "odom" || frame == "base_footprint" || frame == "base_link") {
        painter.setPen(QColor(190, 200, 215, 200));
        painter.drawText(origin + QPointF(7.0, -7.0), QString::fromStdString(frame));
      }
    }
    painter.restore();
  });

  // 계획 경로들 (map 좌표)
  const auto draw_path = [&](const std::shared_ptr<const srf_engine::msgs::Path>& path, const QColor& color) {
    if (!path || path->poses.empty()) {
      return;
    }
    std::vector<QPointF> points;
    points.reserve(path->poses.size());
    std::optional<srf_engine::msgs::TransformStamped> transform;
    if (!path->header.frame_id.empty() && path->header.frame_id != "map") {
      transform = tf("map", path->header.frame_id);
      if (!transform) {
        return;
      }
    }
    std::vector<std::tuple<double, double, double>> world;
    world.reserve(path->poses.size());
    const double yaw_offset = transform ? srf_engine::math::yaw_of(transform->transform.rotation) : 0.0;
    for (const auto& pose : path->poses) {
      srf_engine::msgs::Vector3 p{pose.pose.position.x, pose.pose.position.y, 0.0};
      if (transform) {
        p = srf_engine::math::apply(transform->transform, p);
      }
      points.push_back(to_screen(p.x, p.y));
      world.emplace_back(p.x, p.y, srf_engine::math::yaw_of(pose.pose.orientation) + yaw_offset);
    }
    painter.setPen(QPen(color, 1.5));
    painter.setBrush(Qt::NoBrush);
    painter.drawPolyline(points.data(), static_cast<int>(points.size()));
    double accumulated = 1e9;  // 첫 웨이포인트도 표시
    const QColor arrow_color(color.red(), color.green(), color.blue(), 210);
    for (std::size_t index = 0; index < world.size(); ++index) {
      if (index > 0) {
        accumulated += std::hypot(std::get<0>(world[index]) - std::get<0>(world[index - 1]),
                                  std::get<1>(world[index]) - std::get<1>(world[index - 1]));
      }
      if (accumulated >= 0.5 || index + 1 == world.size()) {
        accumulated = 0.0;
        const QPointF point = to_screen(std::get<0>(world[index]), std::get<1>(world[index]));
        painter.setPen(QPen(color, 1.5));
        painter.setBrush(arrow_color);
        painter.drawEllipse(point, 2.4, 2.4);  // 웨이포인트 점
        painter.setBrush(Qt::NoBrush);
        const double length = (index + 1 == world.size() ? 0.22 : 0.16) * zoom_;
        draw_arrow(painter, point, std::get<2>(world[index]), length, arrow_color);
      }
    }
  };
  each("plan", [&](AppPaint&) { draw_path(model_.plan(), QColor(80, 235, 130, 230)); });
  each("local_plan", [&](AppPaint&) { draw_path(model_.local_plan(), QColor(255, 220, 90, 200)); });

  // Multi Goal로 찍은 웨이포인트 (방향 포함)
  QFont waypoint_font("Menlo");
  waypoint_font.setPixelSize(11);
  painter.setFont(waypoint_font);
  for (std::size_t index = 0; index < waypoints_.size(); ++index) {
    const auto& [x, y, yaw] = waypoints_[index];
    const QPointF point = to_screen(x, y);
    painter.setPen(QPen(QColor(255, 205, 60, 240), 2.0));
    painter.setBrush(QColor(255, 205, 60, 220));
    painter.drawEllipse(point, 4.0, 4.0);
    painter.setBrush(Qt::NoBrush);
    draw_arrow(painter, point, yaw, 0.20 * zoom_, QColor(255, 205, 70, 230));
    painter.setPen(QColor(255, 235, 150));
    painter.drawText(point + QPointF(8.0, -8.0), QString("#%1").arg(index + 1));
  }

  if (goal_) {  // 주행 목표: 십자 + 도착 방향
    const auto& [x, y, yaw] = *goal_;
    const QPointF point = to_screen(x, y);
    painter.setPen(QPen(QColor(84, 209, 140), 2.0));
    painter.drawLine(point - QPointF(7.0, 0.0), point + QPointF(7.0, 0.0));
    painter.drawLine(point - QPointF(0.0, 7.0), point + QPointF(0.0, 7.0));
    draw_arrow(painter, point, yaw, 22.0, QColor(84, 209, 140));
  }

  // 스캔
  each("scan", [&](AppPaint&) {
    const auto scan = model_.scan();
    if (!scan) return;
    if (const auto sensor = tf("map", scan->header.frame_id)) {
      const double yaw = srf_engine::math::yaw_of(sensor->transform.rotation);
      const double sx = sensor->transform.translation.x;
      const double sy = sensor->transform.translation.y;
      const double c = std::cos(yaw);
      const double s = std::sin(yaw);
      std::vector<QPointF> points;
      points.reserve(scan->ranges.size());
      for (std::size_t index = 0; index < scan->ranges.size(); ++index) {
        const double range = static_cast<double>(scan->ranges[index]);
        if (!std::isfinite(range) || range < scan->range_min || range > scan->range_max) {
          continue;
        }
        const double angle = scan->angle_min + static_cast<double>(index) * scan->angle_increment;
        const double px = range * std::cos(angle);
        const double py = range * std::sin(angle);
        points.push_back(to_screen(sx + c * px - s * py, sy + s * px + c * py));
      }
      painter.setPen(QPen(QColor(255, 80, 80, 210), 2.0));
      painter.drawPoints(points.data(), static_cast<int>(points.size()));
    }
  });

  // 실제 주행 궤적 (진짜 경로)
  for (const auto& name : names) {  // kept also while it is not drawn
    const AppScope scope(name);
    auto& trail = apps_[name].trail;
    const auto body = tf("map", "base_footprint");
    if (!body) continue;
    const double rx = body->transform.translation.x;
    const double ry = body->transform.translation.y;
    if (trail.empty() || std::hypot(rx - trail.back().first, ry - trail.back().second) > 0.05) {
      trail.emplace_back(rx, ry);
      while (trail.size() > 4000) {
        trail.pop_front();
      }
    }
    if (trail.size() > 1 && draws("trail")) {
      std::vector<QPointF> points;
      points.reserve(trail.size());
      for (const auto& [x, y] : trail) {
        points.push_back(to_screen(x, y));
      }
      painter.setPen(QPen(QColor(140, 185, 255, 190), 1.6));
      painter.drawPolyline(points.data(), static_cast<int>(points.size()));
      double accumulated = 0.0;
      for (std::size_t index = 1; index < trail.size(); ++index) {
        accumulated += std::hypot(trail[index].first - trail[index - 1].first,
                                  trail[index].second - trail[index - 1].second);
        if (accumulated >= 1.0 && index + 1 < trail.size()) {
          accumulated = 0.0;
          const double angle = std::atan2(trail[index].second - trail[index - 1].second,
                                          trail[index].first - trail[index - 1].first);
          const QPointF point = to_screen(trail[index].first, trail[index].second);
          painter.setBrush(QColor(140, 185, 255, 210));
          painter.drawEllipse(point, 2.0, 2.0);
          painter.setBrush(Qt::NoBrush);
          draw_arrow(painter, point, angle, 0.12 * zoom_, QColor(140, 185, 255, 210));
        }
      }
    }
  }

  // /odom, EKF filtered 궤적 화살표 (map 기준)
  const auto draw_odom_arrow = [&](const std::shared_ptr<const srf_engine::msgs::Odometry>& message, const QColor& color,
                                   const char* name) {
    if (!message) {
      return;
    }
    const auto frame_transform = tf("map", message->header.frame_id);
    if (!frame_transform) {
      return;
    }
    const srf_engine::msgs::Transform local{{message->pose.pose.position.x, message->pose.pose.position.y,
                                 message->pose.pose.position.z},
                                message->pose.pose.orientation};
    const srf_engine::msgs::Transform composed = srf_engine::math::compose(frame_transform->transform, local);
    const double x = composed.translation.x;
    const double y = composed.translation.y;
    const double yaw = srf_engine::math::yaw_of(composed.rotation);
    const QPointF origin = to_screen(x, y);
    const QPointF end = to_screen(x + std::cos(yaw) * 0.36, y + std::sin(yaw) * 0.36);
    painter.setPen(QPen(color, 2.0));
    painter.drawLine(origin, end);
    const double head = 0.05 * zoom_;
    painter.drawLine(end, QPointF(end.x() - std::cos(yaw - 0.5) * head, end.y() + std::sin(yaw - 0.5) * head));
    painter.drawLine(end, QPointF(end.x() - std::cos(yaw + 0.5) * head, end.y() + std::sin(yaw + 0.5) * head));
    painter.setPen(QColor(color.red(), color.green(), color.blue(), 210));
    painter.drawText(origin + QPointF(7.0, 10.0), QString::fromUtf8(name));
  };
  each("odom", [&](AppPaint&) {
    draw_odom_arrow(model_.odom(), QColor(255, 95, 210, 230), "wheel odom");
    draw_odom_arrow(model_.filtered(), QColor(80, 220, 255, 230), "EKF filtered");
  });

  // 로봇 (base_footprint)
  each("model", [&](AppPaint&) {
    const auto app = tf("map", "base_footprint");
    if (!app) return;
    const double yaw = srf_engine::math::yaw_of(app->transform.rotation);
    const double x = app->transform.translation.x;
    const double y = app->transform.translation.y;
    const double c = std::cos(yaw);
    const double s = std::sin(yaw);
    const auto point = [&](double forward, double left) { return to_screen(x + c * forward - s * left, y + s * forward + c * left); };
    const auto parts = model_.robot_model().visuals([&tf](const std::string& link) -> std::optional<srf_engine::msgs::Transform> {
      const auto at = tf("map", link);
      return at ? std::optional(at->transform) : std::nullopt;
    });
    model_.robot_model().draw_from_above(painter, parts, [this](double mx, double my) { return to_screen(mx, my); }, zoom_);
    QPolygonF triangle;
    triangle << point(0.27, 0.0) << point(-0.14, 0.12) << point(-0.14, -0.12);
    painter.setBrush(parts.empty() ? QBrush(QColor(70, 140, 255, 200)) : QBrush(Qt::NoBrush));  // 메시를 그렸으면 방향 표시는 테두리만
    painter.setPen(QPen(parts.empty() ? QColor(210, 225, 255, 240) : QColor(70, 140, 255, 230), 1.5));
    painter.drawPolygon(triangle);
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(point(0.0, 0.0), 3.0, 3.0);
  });

  const auto at = [this](double x, double y) { return to_screen(x, y); };
  for (const auto& overlay : overlays_) {
    painter.save();
    overlay(painter, at, zoom_);
    painter.restore();
  }
  if (names_) {
    painter.save();
    names_(painter, at, zoom_);
    painter.restore();
  }

  // 도구 드래그 미리보기 (2D Pose Estimate / Goal / Multi)
  if (tool_dragging_) {
    QColor color(80, 235, 145, 240);
    if (tool_ == "goal") {
      color = QColor(255, 95, 205, 240);
    } else if (tool_ == "multi") {
      color = QColor(255, 210, 70, 240);
    }
    const double dx = tool_current_map_.x() - tool_start_map_.x();
    const double dy = tool_current_map_.y() - tool_start_map_.y();
    const double distance = std::hypot(dx, dy);
    const double yaw = distance > 0.03 ? std::atan2(dy, dx) : 0.0;
    const double length = std::max(0.6, distance);
    const QPointF start = to_screen(tool_start_map_.x(), tool_start_map_.y());
    const QPointF end = to_screen(tool_start_map_.x() + std::cos(yaw) * length,
                                  tool_start_map_.y() + std::sin(yaw) * length);
    painter.setPen(QPen(color, 3.0));
    painter.drawLine(start, end);
    const double head = std::min(0.04 * zoom_, 0.15 * length * zoom_);
    painter.drawLine(end, QPointF(end.x() - std::cos(yaw - 0.5) * head, end.y() + std::sin(yaw - 0.5) * head));
    painter.drawLine(end, QPointF(end.x() - std::cos(yaw + 0.5) * head, end.y() + std::sin(yaw + 0.5) * head));
    painter.setBrush(QColor(color.red(), color.green(), color.blue(), 60));
    painter.drawEllipse(start, 6.0, 6.0);
    painter.setBrush(Qt::NoBrush);
  }

  draw_app_readout(painter, model_, has_cursor_ && underMouse() ? std::optional(cursor_map_) : std::nullopt);
  model_.robot_model().draw_note(painter, rect());
}

void MapView2D::mousePressEvent(QMouseEvent* event) {
  setFocus(Qt::MouseFocusReason);
  if (event->button() == Qt::LeftButton && pick_ && map_) {
    unsetCursor();
    std::exchange(pick_, nullptr)(to_map(event->position()));
    return;
  }
  if (event->button() == Qt::LeftButton && !tool_.empty()) {
    tool_dragging_ = true;
    tool_start_map_ = to_map(event->position());
    tool_current_map_ = tool_start_map_;
    update();
    return;
  }
  if (event->button() == Qt::LeftButton || event->button() == Qt::MiddleButton) {
    dragging_ = true;
    last_mouse_ = event->position().toPoint();
    setCursor(Qt::ClosedHandCursor);
  }
}

void MapView2D::mouseMoveEvent(QMouseEvent* event) {
  cursor_map_ = to_map(event->position());  // 정보 줄의 커서 좌표 (웹처럼 머리 줄이 아니라 지도 위)
  has_cursor_ = true;
  if (!tool_dragging_ && !dragging_) update();
  if (tool_dragging_) {
    tool_current_map_ = to_map(event->position());
    update();
    return;
  }
  if (!dragging_) {
    return;
  }
  set_follow(false);
  const QPoint current = event->position().toPoint();
  offset_x_ += current.x() - last_mouse_.x();
  offset_y_ += current.y() - last_mouse_.y();
  last_mouse_ = current;
  update();
}

void MapView2D::mouseReleaseEvent(QMouseEvent* event) {
  if (tool_dragging_) {
    tool_dragging_ = false;
    tool_current_map_ = to_map(event->position());
    const double dx = tool_current_map_.x() - tool_start_map_.x();
    const double dy = tool_current_map_.y() - tool_start_map_.y();
    const double yaw = (dx * dx + dy * dy > 1e-4) ? std::atan2(dy, dx) : 0.0;
    emit tool_pose(tool_start_map_.x(), tool_start_map_.y(), yaw);
    if (tool_ != "multi") {
      set_tool("");
    }
    update();
    return;
  }
  dragging_ = false;
  unsetCursor();
}

void MapView2D::keyPressEvent(QKeyEvent* event) {
  if (event->key() == Qt::Key_Escape && pick_) {
    pick_point(nullptr);
    event->accept();
    return;
  }
  if (event->isAutoRepeat()) {
    event->accept();
    return;
  }
  if (qwerty_key(event) == Qt::Key_F) return set_follow(!follow_);
  QWidget::keyPressEvent(event);
}

void MapView2D::wheelEvent(QWheelEvent* event) {
  const QPointF cursor = event->position();
  const double before_x = origin_x_ + (cursor.x() - offset_x_) / zoom_;
  const double before_y = origin_y_ + (offset_y_ - cursor.y()) / zoom_;
  const double factor = std::exp(event->angleDelta().y() / 600.0);
  zoom_ = std::clamp(zoom_ * factor, 1.0, 800.0);
  offset_x_ = cursor.x() - (before_x - origin_x_) * zoom_;
  offset_y_ = cursor.y() + (before_y - origin_y_) * zoom_;
  update();
}

}  // namespace srf_viz::qt
