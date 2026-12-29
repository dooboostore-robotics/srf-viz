#include "srf_viz/qt/scene_view.hpp"

#include "app_readout.hpp"

#include "srf_viz/qt/costmap_color.hpp"
#include "srf_viz/qt/key_bindings.hpp"

#include <QAction>
#include <QFocusEvent>
#include <QFont>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QResizeEvent>
#include <QStringList>
#include <QTransform>
#include <QVector4D>
#include <QWheelEvent>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstddef>
#include <cstdlib>
#include <limits>
#include <utility>

#include "srf_engine/cloud_io.hpp"
#include "srf_engine/math.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

namespace {

constexpr double kPi = 3.14159265358979323846;

QImage build_grid_image(const srf_engine::msgs::OccupancyGrid& grid, bool costmap) {
  const int width = static_cast<int>(grid.info.width);
  const int height = static_cast<int>(grid.info.height);
  if (width <= 0 || height <= 0 || grid.data.size() < static_cast<std::size_t>(width * height)) {
    return {};
  }
  QImage image(width, height, QImage::Format_ARGB32);
  image.fill(Qt::transparent);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const int value = grid.data[static_cast<std::size_t>(y * width + x)];
      QColor color;
      if (costmap) {
        color = costmap_color(value);
        if (color.alpha() == 0) {
          continue;
        }
      } else {
        if (value < 0) {
          color = QColor(85, 88, 105, 18);  // 모름: 아주 흐리게
        } else if (value >= 50) {
          color = QColor(245, 246, 250, 255);  // 벽: 밝게
        } else {
          color = QColor(62, 88, 125, 110 + value);  // 빈 곳: 배경과 구분되게
        }
      }
      image.setPixelColor(x, height - 1 - y, color);
    }
  }
  return image;
}

srf_engine::msgs::Transform transform_of(const srf_engine::msgs::Pose& pose) {
  return {{pose.position.x, pose.position.y, pose.position.z}, pose.orientation};
}

}  // namespace

SceneView::SceneView(VizModel& model, QWidget* parent) : QWidget(parent), model_(model) {
  setFocusPolicy(Qt::StrongFocus);
  // 한글 IME가 키를 조합해 버리지 않게 한다 (W/A/S/D가 ㅈ/ㅁ/ㄴ/ㅇ으로 바뀌어도 key_bindings가 복원).
  setAttribute(Qt::WA_InputMethodEnabled, false);
  setMouseTracking(true);
  setMinimumSize(320, 240);
  for (const auto& key : {"grid", "tf", "model", "scan", "imu", "odom", "filtered", "map", "global_costmap",
                          "local_costmap", "plan", "local_plan", "trail", "axes"}) {
    enabled_[key] = true;
  }
  // off: collision · joint_axes until chosen, logs · status (the text over the picture) because the web has none
  fps_clock_.start();
  reset_camera();
}

void SceneView::set_enabled(const std::string& key, bool value) {
  enabled_[key] = value;
  if (key == "trail" && !value) {
    trail_.clear();
  }
  update();
}

bool SceneView::enabled(const std::string& key) const {
  auto it = enabled_.find(key);
  return it != enabled_.end() && it->second;
}

void SceneView::set_follow(bool follow) {
  follow_ = follow;
  if (follow_) {
    follow_target_ = camera_.target;
  }
  emit follow_changed(follow_);
  update();
}

void SceneView::set_camera_distance(double distance) {
  camera_.distance = std::clamp(distance, 0.4, 40.0);
  update();
}

void SceneView::set_waypoints(const std::vector<std::tuple<double, double, double>>& waypoints) {
  waypoints_ = waypoints;
  update();
}

void SceneView::set_tool(const std::string& tool) {
  tool_ = (tool == "initialpose" || tool == "goal" || tool == "multi") ? tool : std::string{};
  tool_dragging_ = false;
  tool_start_ground_.reset();
  tool_current_ground_.reset();
  emit tool_changed(QString::fromStdString(tool_));
  update();
}

void SceneView::reset_camera() {
  camera_ = home_.value_or(Camera{});
  follow_ = !home_;
  follow_target_ = camera_.target;
  trail_.clear();
  emit follow_changed(follow_);
  update();
}

void SceneView::look_from(double yaw, double pitch, double distance, const QVector3D& target) {
  home_ = Camera{yaw, pitch, distance, target};
  reset_camera();
}

void SceneView::draw_way(QPainter& painter, const std::string& frame, const std::vector<srf_engine::msgs::Vector3>& points, const QColor& color, double width) const {
  const auto at = model_.transform_in_fixed(frame);
  if (!at) return;
  std::optional<QVector3D> last;
  for (const auto& point : points) {
    const auto p = srf_engine::math::apply(at->transform, point);
    const QVector3D now(static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z));
    if (last) draw_line(painter, *last, now, color, width);
    last = now;
  }
}

void SceneView::fixed_frame_changed() {
  trail_.clear();
  map_cached_.reset();
  global_costmap_cached_.reset();
  local_costmap_cached_.reset();
  update();
}

void SceneView::update_camera() {
  if (!follow_) {
    return;
  }
  if (const auto position = robot_position()) {
    follow_target_ += (*position - follow_target_) * 0.12F;
    camera_.target = follow_target_;
  }
}

void SceneView::compute_matrix() {
  view_width_ = std::max(1, width());
  view_height_ = std::max(1, height());
  const double cp = std::cos(camera_.pitch);
  const double sp = std::sin(camera_.pitch);
  const QVector3D eye = camera_.target +
                        QVector3D(static_cast<float>(cp * std::cos(camera_.yaw)),
                                  static_cast<float>(cp * std::sin(camera_.yaw)), static_cast<float>(sp)) *
                            static_cast<float>(camera_.distance);
  QMatrix4x4 view;
  view.lookAt(eye, camera_.target, QVector3D(0.0F, 0.0F, 1.0F));
  QMatrix4x4 projection;
  projection.perspective(58.0F, static_cast<float>(view_width_) / static_cast<float>(view_height_), 0.03F, 250.0F);
  matrix_ = projection * view;
}

std::optional<QVector3D> SceneView::screen_to_plane(const QPoint& point, float plane_z) const {
  if (view_width_ <= 0 || view_height_ <= 0) {
    return std::nullopt;
  }
  const QMatrix4x4 inverse = matrix_.inverted();
  const auto unproject = [&](float depth) -> std::optional<QVector3D> {
    const QVector4D clip(2.0F * static_cast<float>(point.x()) / static_cast<float>(view_width_) - 1.0F,
                         1.0F - 2.0F * static_cast<float>(point.y()) / static_cast<float>(view_height_), depth, 1.0F);
    const QVector4D world = inverse * clip;
    if (std::abs(world.w()) < 1e-9F) {
      return std::nullopt;
    }
    return QVector3D(world.x() / world.w(), world.y() / world.w(), world.z() / world.w());
  };
  const auto near = unproject(-1.0F);
  const auto far = unproject(1.0F);
  if (!near || !far) {
    return std::nullopt;
  }
  const QVector3D direction = *far - *near;
  if (std::abs(direction.z()) < 1e-6F) {
    return std::nullopt;
  }
  const float t = (plane_z - near->z()) / direction.z();
  if (t < 0.0F) {
    return std::nullopt;
  }
  return *near + direction * t;
}

std::optional<QVector3D> SceneView::screen_to_ground(const QPoint& point) const {
  return screen_to_plane(point, 0.0F);
}

SceneView::Projected SceneView::project(const QVector3D& point) const {
  const QVector4D clip = matrix_ * QVector4D(point, 1.0F);
  if (clip.w() <= 1e-6F) {
    return {QPointF{}, false};
  }
  const QVector3D ndc = clip.toVector3D() / clip.w();
  if (ndc.z() < -1.0F || ndc.z() > 1.0F) {
    return {QPointF{}, false};
  }
  return {QPointF((ndc.x() + 1.0F) * 0.5F * static_cast<float>(view_width_),
                  (1.0F - ndc.y()) * 0.5F * static_cast<float>(view_height_)),
          true};
}

std::optional<srf_engine::msgs::PoseStamped> SceneView::robot_pose() const {
  for (const auto& frame : {"base_footprint", "base_link"}) {
    if (auto pose = model_.pose_in_fixed(frame)) {
      return pose;
    }
  }
  const auto filtered = model_.filtered();
  if (filtered) {
    const auto frame_transform = model_.transform_in_fixed(filtered->header.frame_id);
    if (frame_transform) {
      const srf_engine::msgs::Transform pose_transform = transform_of(filtered->pose.pose);
      const srf_engine::msgs::Transform composed = srf_engine::math::compose(frame_transform->transform, pose_transform);
      srf_engine::msgs::PoseStamped pose;
      pose.header.frame_id = model_.fixed_frame();
      pose.pose.position = {composed.translation.x, composed.translation.y, composed.translation.z};
      pose.pose.orientation = composed.rotation;
      return pose;
    }
  }
  return std::nullopt;
}

std::optional<QVector3D> SceneView::robot_position() const {
  if (const auto pose = robot_pose()) {
    return QVector3D(static_cast<float>(pose->pose.position.x), static_cast<float>(pose->pose.position.y),
                     static_cast<float>(model_.pose_in_fixed("base_link").value_or(*pose).pose.position.z));  // 높이는 몸 (드론) — base_footprint 는 바닥이다
  }
  return std::nullopt;
}

srf_engine::msgs::Transform SceneView::link_transform(const std::string& frame) const {
  if (const auto transform = model_.transform_in_fixed(frame)) {
    return transform->transform;
  }
  return srf_engine::math::kIdentity;
}

void SceneView::draw_line(QPainter& painter, const QVector3D& a, const QVector3D& b, const QColor& color,
                          double width) const {
  // the part behind the eye is cut off, the rest of the line stays
  QVector4D from = matrix_ * QVector4D(a, 1.0F), to = matrix_ * QVector4D(b, 1.0F);
  const float near_from = from.z() + from.w(), near_to = to.z() + to.w();
  if (near_from <= 0.0F && near_to <= 0.0F) return;
  if (near_from <= 0.0F) from += (to - from) * (near_from / (near_from - near_to) + 1e-4F);
  else if (near_to <= 0.0F) to += (from - to) * (near_to / (near_to - near_from) + 1e-4F);
  if (from.w() <= 1e-6F || to.w() <= 1e-6F) return;
  const auto at = [this](const QVector4D& clip) {
    return QPointF((clip.x() / clip.w() + 1.0F) * 0.5F * static_cast<float>(view_width_), (1.0F - clip.y() / clip.w()) * 0.5F * static_cast<float>(view_height_));
  };
  painter.setPen(QPen(color, width));
  painter.drawLine(at(from), at(to));
}

void SceneView::draw_face(QPainter& painter, const std::vector<QVector3D>& points, const QColor& fill,
                          const QColor& outline) const {
  QPolygonF polygon;
  for (const auto& point : points) {
    const Projected projected = project(point);
    if (!projected.visible) {
      return;
    }
    polygon << projected.point;
  }
  painter.setBrush(fill);
  painter.setPen(QPen(outline, 1.0));
  painter.drawPolygon(polygon);
  painter.setBrush(Qt::NoBrush);
}

void SceneView::draw_box(QPainter& painter, const srf_engine::msgs::Transform& transform, const std::array<double, 3>& size,
                         const QColor& fill, const QColor& outline) const {
  const double hx = size[0] / 2.0;
  const double hy = size[1] / 2.0;
  const double hz = size[2] / 2.0;
  std::array<QVector3D, 8> corners;
  int index = 0;
  for (int sx : {-1, 1}) {
    for (int sy : {-1, 1}) {
      for (int sz : {-1, 1}) {
        const srf_engine::msgs::Vector3 point = srf_engine::math::apply(transform, srf_engine::msgs::Vector3{sx * hx, sy * hy, sz * hz});
        corners[static_cast<std::size_t>(index++)] =
            QVector3D(static_cast<float>(point.x), static_cast<float>(point.y), static_cast<float>(point.z));
      }
    }
  }
  const auto face = [&](int a, int b, int c, int d) {
    draw_face(painter, {corners[static_cast<std::size_t>(a)], corners[static_cast<std::size_t>(b)],
                        corners[static_cast<std::size_t>(c)], corners[static_cast<std::size_t>(d)]},
              fill, outline);
  };
  // corner index: (sx, sy, sz) = (0,0,0), (0,0,1), (0,1,0), (0,1,1), (1,0,0), (1,0,1), (1,1,0), (1,1,1)
  face(0, 2, 3, 1);  // x-
  face(4, 5, 7, 6);  // x+
  face(0, 1, 5, 4);  // y-
  face(2, 6, 7, 3);  // y+
  face(0, 4, 6, 2);  // z-
  face(1, 3, 7, 5);  // z+
}

void SceneView::draw_yaw_arrow(QPainter& painter, const QVector3D& origin, const srf_engine::msgs::Quaternion& orientation,
                               double length, const QColor& color) const {
  const auto yaw = srf_engine::math::yaw_of(orientation);
  const QVector3D tip = origin + QVector3D(static_cast<float>(std::cos(yaw) * length),
                                           static_cast<float>(std::sin(yaw) * length), 0.0F);
  draw_line(painter, origin, tip, color, 2.0);
  const double head = 0.25 * length;
  for (double offset : {2.6, -2.6}) {
    const double angle = yaw + offset;
    draw_line(painter, tip,
              tip + QVector3D(static_cast<float>(std::cos(angle) * head), static_cast<float>(std::sin(angle) * head),
                              0.0F),
              color, 2.0);
  }
}

void SceneView::draw_label(QPainter& painter, const QVector3D& position, const QString& text,
                           const QColor& color) const {
  const Projected projected = project(position);
  if (!projected.visible) {
    return;
  }
  QFont font("Helvetica");
  font.setPixelSize(10);
  painter.setFont(font);
  painter.setPen(color);
  painter.drawText(projected.point + QPointF(3.0, -3.0), text);
}

void SceneView::draw_grid(QPainter& painter) const {
  // 1 m, the two through the origin a little brighter (web draw3dGrid)
  constexpr int kExtent = 5;
  for (int i = -kExtent; i <= kExtent; ++i) {
    const QColor color(i == 0 ? "#2a3850" : "#141c27");
    const auto at = static_cast<float>(i), end = static_cast<float>(kExtent);
    draw_line(painter, QVector3D(at, -end, 0.0F), QVector3D(at, end, 0.0F), color);
    draw_line(painter, QVector3D(-end, at, 0.0F), QVector3D(end, at, 0.0F), color);
  }
}

void SceneView::draw_axes(QPainter& painter) const {
  // 화면 기준 프레임의 원점 축
  draw_line(painter, QVector3D(0, 0, 0), QVector3D(0.6F, 0, 0), QColor(255, 80, 80), 2.0);
  draw_line(painter, QVector3D(0, 0, 0), QVector3D(0, 0.6F, 0), QColor(80, 255, 120), 2.0);
  draw_line(painter, QVector3D(0, 0, 0), QVector3D(0, 0, 0.6F), QColor(90, 140, 255), 2.0);
  if (!enabled("tf")) {
    return;
  }
  for (const auto& frame : model_.tf_buffer().all_frames()) {
    const auto transform = model_.transform_in_fixed(frame);
    if (!transform) {
      continue;
    }
    const srf_engine::msgs::Transform& t = transform->transform;
    const QVector3D origin(static_cast<float>(t.translation.x), static_cast<float>(t.translation.y),
                           static_cast<float>(t.translation.z));
    const srf_engine::msgs::Vector3 x = srf_engine::math::rotate(t.rotation, {0.12, 0.0, 0.0});
    const srf_engine::msgs::Vector3 y = srf_engine::math::rotate(t.rotation, {0.0, 0.12, 0.0});
    const srf_engine::msgs::Vector3 z = srf_engine::math::rotate(t.rotation, {0.0, 0.0, 0.12});
    draw_line(painter, origin, origin + QVector3D(static_cast<float>(x.x), static_cast<float>(x.y), static_cast<float>(x.z)),
              QColor(255, 90, 90, 200), 1.2);
    draw_line(painter, origin, origin + QVector3D(static_cast<float>(y.x), static_cast<float>(y.y), static_cast<float>(y.z)),
              QColor(90, 235, 120, 200), 1.2);
    draw_line(painter, origin, origin + QVector3D(static_cast<float>(z.x), static_cast<float>(z.y), static_cast<float>(z.z)),
              QColor(110, 150, 255, 200), 1.2);
    if (enabled("frame_names")) {  // off: the web writes no names here
      draw_label(painter, origin, QString::fromStdString(frame), QColor(190, 200, 215, 190));
    }
  }
}

void SceneView::draw_joint_axes(QPainter& painter) const {
  for (const char* name : {"wheel_left_link", "wheel_right_link", "link2", "link3", "link4", "link5",
                           "end_effector_link"}) {
    const auto transform = model_.transform_in_fixed(name);
    if (!transform) {
      continue;
    }
    const srf_engine::msgs::Transform& t = transform->transform;
    const QVector3D origin(static_cast<float>(t.translation.x), static_cast<float>(t.translation.y),
                           static_cast<float>(t.translation.z));
    const srf_engine::msgs::Vector3 x = srf_engine::math::rotate(t.rotation, {0.04, 0.0, 0.0});
    const srf_engine::msgs::Vector3 y = srf_engine::math::rotate(t.rotation, {0.0, 0.04, 0.0});
    const srf_engine::msgs::Vector3 z = srf_engine::math::rotate(t.rotation, {0.0, 0.0, 0.04});
    draw_line(painter, origin, origin + QVector3D(x.x, x.y, x.z), QColor(255, 90, 90, 210), 1.4);
    draw_line(painter, origin, origin + QVector3D(y.x, y.y, y.z), QColor(90, 235, 120, 210), 1.4);
    draw_line(painter, origin, origin + QVector3D(z.x, z.y, z.z), QColor(110, 150, 255, 210), 1.4);
  }
}

void SceneView::draw_grid_image(QPainter& painter, const srf_engine::msgs::OccupancyGrid& grid, const QImage& image) const {
  const int width = static_cast<int>(grid.info.width);
  const int height = static_cast<int>(grid.info.height);
  if (image.isNull() || width <= 0 || height <= 0) {
    return;
  }
  srf_engine::msgs::Transform frame_transform = srf_engine::math::kIdentity;
  if (grid.header.frame_id != model_.fixed_frame()) {
    const auto transform = model_.transform_in_fixed(grid.header.frame_id);
    if (!transform) {
      return;
    }
    frame_transform = transform->transform;
  }
  const double resolution = grid.info.resolution;
  const double ox = grid.info.origin.position.x;
  const double oy = grid.info.origin.position.y;
  const double width_m = width * resolution;
  const double height_m = height * resolution;
  const srf_engine::msgs::Quaternion origin_rotation = grid.info.origin.orientation;
  const auto to_fixed = [&](double x, double y) {
    const srf_engine::msgs::Vector3 in_map = srf_engine::math::apply(srf_engine::msgs::Transform{{ox, oy, 0.0}, origin_rotation}, srf_engine::msgs::Vector3{x, y, 0.0});
    const srf_engine::msgs::Vector3 in_fixed = srf_engine::math::apply(frame_transform, in_map);
    return QVector3D(static_cast<float>(in_fixed.x), static_cast<float>(in_fixed.y), 0.002F);
  };
  // Row 0 of the picture is the far side (y = height_m). The pixel (u, v) goes to the screen by one 3 x 3 matrix: a map around the eye is drawn too, Qt cuts what is behind
  const auto clip = [&](double x, double y) { return matrix_ * QVector4D(to_fixed(x, y), 1.0F); };
  const QVector4D origin = clip(0.0, height_m);
  const QVector4D along_u = (clip(width_m, height_m) - origin) / static_cast<float>(width), along_v = (clip(0.0, 0.0) - origin) / static_cast<float>(height);
  const auto screen = [this](const QVector4D& c) {
    return QVector3D((c.x() + c.w()) * 0.5F * static_cast<float>(view_width_), (c.w() - c.y()) * 0.5F * static_cast<float>(view_height_), c.w());
  };
  const QVector3D u = screen(along_u), v = screen(along_v), o = screen(origin);
  const QTransform transform(u.x(), u.y(), u.z(), v.x(), v.y(), v.z(), o.x(), o.y(), o.z());
  painter.save();
  painter.setTransform(transform);
  painter.drawImage(QPointF(0.0, 0.0), image);
  painter.restore();
}

void SceneView::draw_map(QPainter& painter) const {
  const auto grid = model_.map();
  const auto slam = model_.slam_status();
  if (!grid || !enabled("map") || (slam && slam->data == "idle") ||
      grid->info.width == 0 || grid->info.height == 0) {
    return;
  }
  srf_engine::msgs::Transform frame_transform = srf_engine::math::kIdentity;
  if (grid->header.frame_id != model_.fixed_frame()) {
    const auto transform = model_.transform_in_fixed(grid->header.frame_id);
    if (!transform) {
      return;
    }
    frame_transform = transform->transform;
  }
  const double resolution = grid->info.resolution;
  const double ox = grid->info.origin.position.x;
  const double oy = grid->info.origin.position.y;
  const srf_engine::msgs::Quaternion origin_rotation = grid->info.origin.orientation;
  const auto to_fixed = [&](double x, double y) {
    const srf_engine::msgs::Vector3 in_map = srf_engine::math::apply(srf_engine::msgs::Transform{{ox, oy, 0.0}, origin_rotation}, srf_engine::msgs::Vector3{x, y, 0.0});
    const srf_engine::msgs::Vector3 in_fixed = srf_engine::math::apply(frame_transform, in_map);
    return project(QVector3D(static_cast<float>(in_fixed.x), static_cast<float>(in_fixed.y), 0.01F));
  };
  const double width_m = grid->info.width * resolution;
  const double height_m = grid->info.height * resolution;
  const auto corner = [&](double x, double y) { return to_fixed(x, y); };
  const auto tl = corner(0.0, height_m);
  const auto tr = corner(width_m, height_m);
  const auto br = corner(width_m, 0.0);
  const auto bl = corner(0.0, 0.0);
  if (tl.visible && tr.visible && br.visible && bl.visible) {
    painter.setPen(QPen(QColor(0, 150, 230, 150), 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawPolygon(QPolygonF() << tl.point << tr.point << br.point << bl.point);
  }

  const std::uint32_t width = grid->info.width;
  const std::uint32_t height = grid->info.height;
  if (grid->data.size() != static_cast<std::size_t>(width) * height) {
    return;
  }
  // RViz map 스타일: 모르는 곳=어두운 회색, 빈 곳=밝은 회색, 벽=흰색.
  // 한 프레임에 8만 칸을 project하므로 색깔별로 모아 drawPoints로 한 번에 그린다.
  std::vector<QPointF> unknown;
  std::vector<QPointF> free_space;
  std::vector<QPointF> occupied;
  const std::size_t cells = static_cast<std::size_t>(width) * height;
  unknown.reserve(cells * 3 / 4);
  free_space.reserve(cells / 4);
  occupied.reserve(cells / 20);
  for (std::uint32_t y = 0; y < height; ++y) {
    for (std::uint32_t x = 0; x < width; ++x) {
      const std::int8_t value = grid->data[static_cast<std::size_t>(y) * width + x];
      const auto projected = to_fixed((static_cast<double>(x) + 0.5) * resolution,
                                     (static_cast<double>(y) + 0.5) * resolution);
      if (!projected.visible) {
        continue;
      }
      if (value < 0) {
        unknown.push_back(projected.point);
      } else if (value >= 50) {
        occupied.push_back(projected.point);
      } else {
        free_space.push_back(projected.point);
      }
    }
  }
  if (!unknown.empty()) {
    painter.setPen(QPen(QColor(75, 78, 88, 170), 1.0));
    painter.drawPoints(unknown.data(), static_cast<int>(unknown.size()));
  }
  if (!free_space.empty()) {
    painter.setPen(QPen(QColor(185, 190, 200, 190), 1.0));
    painter.drawPoints(free_space.data(), static_cast<int>(free_space.size()));
  }
  if (!occupied.empty()) {
    painter.setPen(QPen(QColor(248, 249, 252, 245), 2.0));
    painter.drawPoints(occupied.data(), static_cast<int>(occupied.size()));
  }
}

void SceneView::draw_costmap(QPainter& painter, const std::shared_ptr<const srf_engine::msgs::OccupancyGrid>& grid, QImage& image,
                             std::shared_ptr<const srf_engine::msgs::OccupancyGrid>& cache, const char* label) const {
  (void)label;
  if (!grid) {
    return;
  }
  if (grid != cache) {
    image = build_grid_image(*grid, true);
    cache = grid;
  }
  draw_grid_image(painter, *grid, image);
}

void SceneView::draw_parts(QPainter& painter, const std::vector<RobotModel::Part>& parts, int alpha) const {
  // 부품마다 화면 행렬 = 카메라 × 부품의 자세. 메시는 제 좌표 그대로 둔다
  std::vector<core::ScreenMatrix> screens;
  QRectF area;
  const double width = view_width_, height = view_height_;
  for (const auto& part : parts) {
    const auto& t = part.transform;
    QMatrix4x4 pose;
    pose.translate(static_cast<float>(t.translation.x), static_cast<float>(t.translation.y), static_cast<float>(t.translation.z));
    pose.rotate(QQuaternion(static_cast<float>(t.rotation.w), static_cast<float>(t.rotation.x), static_cast<float>(t.rotation.y), static_cast<float>(t.rotation.z)));
    const QMatrix4x4 clip = matrix_ * pose;
    auto& screen = screens.emplace_back();
    for (int c = 0; c < 4; ++c) {
      const auto k = static_cast<std::size_t>(c);
      screen[0][k] = (clip(0, c) + clip(3, c)) * width / 2.0;
      screen[1][k] = (clip(3, c) - clip(1, c)) * height / 2.0;
      screen[2][k] = clip(3, c);
    }
    const auto bounds = part.solid->bounds();
    for (int i = 0; bounds && i < 8; ++i) {
      double v[3];
      for (std::size_t r = 0; r < 3; ++r) v[r] = screen[r][0] * (i & 1 ? bounds->second : bounds->first)[0] + screen[r][1] * (i & 2 ? bounds->second : bounds->first)[1] + screen[r][2] * (i & 4 ? bounds->second : bounds->first)[2] + screen[r][3];
      if (v[2] < 0.05) { area = QRectF(0, 0, width, height); continue; }  // 카메라에 걸친다: 화면 전체에
      area |= QRectF(v[0] / v[2] - 1, v[1] / v[2] - 1, 2, 2);
    }
  }
  const QRect box = area.toAlignedRect() & QRect(0, 0, view_width_, view_height_);
  if (box.isEmpty()) return;
  // 로봇이 덮는 만큼만, 가로 · 세로 두 배로 칠해 줄인다 (작은 나사 · 모서리가 점점이 깨지지 않게). 화면을 거의 다 덮으면 그대로
  const int fine = box.width() * box.height() < 500000 ? 2 : 1;
  core::PointCanvas canvas(box.width() * fine, box.height() * fine);
  const QVector3D light = QVector3D(0.35F, -0.45F, 0.82F).normalized();
  for (std::size_t i = 0; i < parts.size(); ++i) {
    for (std::size_t c = 0; c < 4; ++c) screens[i][0][c] = fine * (screens[i][0][c] - box.x() * screens[i][2][c]), screens[i][1][c] = fine * (screens[i][1][c] - box.y() * screens[i][2][c]);
    const auto& q = parts[i].transform.rotation;
    const QVector3D local = QQuaternion(static_cast<float>(q.w), static_cast<float>(q.x), static_cast<float>(q.y), static_cast<float>(q.z)).conjugated().rotatedVector(light);
    core::MeshLook look;
    look.paint = {parts[i].color.rgb() & 0xffffffU, {local.x(), local.y(), local.z()}};
    parts[i].solid->draw(screens[i], canvas, look);
  }
  QImage image(canvas.width, canvas.height, QImage::Format_ARGB32_Premultiplied);
  for (int y = 0; y < canvas.height; ++y) {
    auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
    for (int x = 0; x < canvas.width; ++x) line[x] = static_cast<QRgb>(canvas.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(canvas.width) + static_cast<std::size_t>(x)].load(std::memory_order_relaxed));
  }
  painter.save();
  painter.setOpacity(alpha / 255.0);  // 다 그린 그림을 한 번에 비친다: 겹친 부품이 진해지지 않는다
  painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
  painter.drawImage(QRectF(box), image);
  painter.restore();
}

void SceneView::draw_robot(QPainter& painter) {
  const auto lookup = [this](const std::string& link) -> std::optional<srf_engine::msgs::Transform> {
    const auto at = model_.transform_in_fixed(link);
    return at ? std::optional(at->transform) : std::nullopt;
  };
  const auto parts = model_.robot_model().visuals(lookup);
  draw_parts(painter, parts, 255);
  if (enabled("collision")) {
    draw_parts(painter, model_.robot_model().collisions(lookup), 70);
  }
  if (parts.empty()) {
    if (const auto pose = robot_pose()) {
      draw_box(painter, transform_of(pose->pose), {0.3, 0.3, 0.12}, QColor(170, 178, 195, 150), QColor(220, 225, 235, 220));
    }
  }
  const auto base = model_.transform_in_fixed("base_footprint");
  if (base) {
    draw_yaw_arrow(painter, QVector3D(static_cast<float>(base->transform.translation.x),
                                      static_cast<float>(base->transform.translation.y), 0.02F),
                   base->transform.rotation, 0.42, QColor(80, 230, 255, 230));
  } else if (const auto pose = robot_pose()) {
    draw_yaw_arrow(painter, QVector3D(static_cast<float>(pose->pose.position.x),
                                      static_cast<float>(pose->pose.position.y), 0.02F),
                   pose->pose.orientation, 0.42, QColor(80, 230, 255, 230));
  }
}

void SceneView::draw_scan(QPainter& painter) const {
  const auto scan = model_.scan();
  if (!scan) {
    return;
  }
  const auto transform = model_.transform_in_fixed(scan->header.frame_id);
  if (!transform) {
    return;
  }
  QPolygonF points;
  const double increment = scan->angle_increment;
  for (std::size_t i = 0; i < scan->ranges.size(); ++i) {
    const float range = scan->ranges[i];
    if (!std::isfinite(range)) {
      continue;
    }
    const double angle = scan->angle_min + static_cast<double>(i) * increment;
    const srf_engine::msgs::Vector3 local{static_cast<double>(range) * std::cos(angle),
                              static_cast<double>(range) * std::sin(angle), 0.0};
    const srf_engine::msgs::Vector3 world = srf_engine::math::apply(transform->transform, local);
    const Projected projected = project(QVector3D(static_cast<float>(world.x), static_cast<float>(world.y), 0.04F));
    if (projected.visible) {
      points << projected.point;
    }
  }
  painter.setPen(QPen(QColor(255, 85, 85, 230), 2.0));
  painter.drawPoints(points);
}

void SceneView::draw_imu(QPainter& painter) const {
  const auto imu = model_.imu();
  if (!imu) {
    return;
  }
  const auto transform = model_.transform_in_fixed(imu->header.frame_id);
  if (!transform) {
    return;
  }
  const QVector3D origin(static_cast<float>(transform->transform.translation.x),
                         static_cast<float>(transform->transform.translation.y),
                         static_cast<float>(transform->transform.translation.z));
  draw_yaw_arrow(painter, origin, imu->orientation, 0.3, QColor(230, 90, 230, 230));
}

void SceneView::draw_odometry_arrows(QPainter& painter) const {
  struct Source {
    std::shared_ptr<const srf_engine::msgs::Odometry> message;
    QColor color;
    const char* name;
    const char* key;
  };
  const Source sources[] = {{model_.odom(), QColor(255, 95, 210, 230), "odom", "odom"},
                            {model_.filtered(), QColor(80, 220, 255, 230), "filtered", "filtered"}};
  for (const auto& source : sources) {
    if (!source.message || !enabled(source.key)) {
      continue;
    }
    const auto frame_transform = model_.transform_in_fixed(source.message->header.frame_id);
    if (!frame_transform) {
      continue;
    }
    const srf_engine::msgs::Transform pose_transform = transform_of(source.message->pose.pose);
    const srf_engine::msgs::Transform composed = srf_engine::math::compose(frame_transform->transform, pose_transform);
    const QVector3D origin(static_cast<float>(composed.translation.x), static_cast<float>(composed.translation.y), 0.03F);
    draw_yaw_arrow(painter, origin, composed.rotation, 0.35, source.color);
    draw_label(painter, origin + QVector3D(0.0F, 0.0F, 0.06F), source.name, source.color);
  }
}

void SceneView::draw_path(QPainter& painter, const std::shared_ptr<const srf_engine::msgs::Path>& path,
                          const QColor& color) const {
  if (!path || path->poses.empty()) {
    return;
  }
  const auto frame_transform = model_.transform_in_fixed(path->header.frame_id);
  if (!frame_transform) {
    return;
  }
  QPolygonF polyline;
  std::vector<QVector3D> points;
  std::vector<double> headings;
  points.reserve(path->poses.size());
  headings.reserve(path->poses.size());
  for (const auto& pose : path->poses) {
    const srf_engine::msgs::Transform local = transform_of(pose.pose);
    const srf_engine::msgs::Transform composed = srf_engine::math::compose(frame_transform->transform, local);
    const QVector3D point(static_cast<float>(composed.translation.x), static_cast<float>(composed.translation.y),
                          static_cast<float>(composed.translation.z) + 0.03F);  // 높이 있는 경로 (드론) 는 그 높이에
    const Projected projected = project(point);
    if (projected.visible) {
      polyline << projected.point;
    }
    points.push_back(point);
    headings.push_back(srf_engine::math::yaw_of(composed.rotation));
  }
  painter.setPen(QPen(color, 1.5));
  painter.setBrush(Qt::NoBrush);
  painter.drawPolyline(polyline);
  double accumulated = 1e9;
  for (std::size_t index = 0; index < points.size(); ++index) {
    if (index > 0) {
      accumulated += std::hypot(static_cast<double>(points[index].x() - points[index - 1].x()),
                                static_cast<double>(points[index].y() - points[index - 1].y()));
    }
    if (accumulated >= 0.5 || index + 1 == points.size()) {
      accumulated = 0.0;
      const double length = (index + 1 == points.size()) ? 0.22 : 0.16;
      const double yaw = headings[index];
      const Projected origin = project(points[index]);
      if (origin.visible) {
        painter.setBrush(color);
        painter.drawEllipse(origin.point, 2.0, 2.0);
        painter.setBrush(Qt::NoBrush);
      }
      const QVector3D end(points[index].x() + static_cast<float>(std::cos(yaw) * length),
                          points[index].y() + static_cast<float>(std::sin(yaw) * length), 0.035F);
      const QVector3D left(points[index].x() + static_cast<float>(std::cos(yaw + 2.56) * 0.03),
                           points[index].y() + static_cast<float>(std::sin(yaw + 2.56) * 0.03), 0.035F);
      const QVector3D right(points[index].x() + static_cast<float>(std::cos(yaw - 2.56) * 0.03),
                            points[index].y() + static_cast<float>(std::sin(yaw - 2.56) * 0.03), 0.035F);
      draw_line(painter, points[index], end, color, 1.4);
      draw_line(painter, end, left, color, 1.4);
      draw_line(painter, end, right, color, 1.4);
    }
  }
}

void SceneView::draw_trail(QPainter& painter) {
  if (const auto focus = model_.focus_robot(); focus != trail_app_) {
    trail_app_ = focus;
    trail_.clear();
  }
  if (!draws("trail")) {
    return;
  }
  const auto filtered = model_.filtered();
  if (!filtered) {
    return;
  }
  const auto frame_transform = model_.transform_in_fixed(filtered->header.frame_id);
  if (!frame_transform) {
    return;
  }
  const srf_engine::msgs::Transform local = transform_of(filtered->pose.pose);
  const srf_engine::msgs::Transform composed = srf_engine::math::compose(frame_transform->transform, local);
  const QVector3D point(static_cast<float>(composed.translation.x), static_cast<float>(composed.translation.y), 0.01F);
  if (trail_.empty() || (point - trail_.back()).length() > 0.02F) {
    trail_.push_back(point);
    while (trail_.size() > 5000) {
      trail_.pop_front();
    }
  }
  if (trail_.size() < 2) {
    return;
  }
  QPolygonF polyline;
  for (const auto& item : trail_) {
    const Projected projected = project(item);
    if (projected.visible) {
      polyline << projected.point;
    }
  }
  painter.setPen(QPen(QColor(80, 220, 255, 130), 1.5));
  painter.drawPolyline(polyline);
  double accumulated = 0.0;
  for (std::size_t index = 1; index < trail_.size(); ++index) {
    accumulated += static_cast<double>((trail_[index] - trail_[index - 1]).length());
    if (accumulated >= 1.0 && index + 1 < trail_.size()) {
      accumulated = 0.0;
      const Projected projected = project(trail_[index]);
      if (!projected.visible) continue;
      const double yaw = std::atan2(static_cast<double>(trail_[index].y() - trail_[index - 1].y()),
                                    static_cast<double>(trail_[index].x() - trail_[index - 1].x()));
      painter.setBrush(QColor(80, 220, 255, 170));
      painter.drawEllipse(projected.point, 2.0, 2.0);
      painter.setBrush(Qt::NoBrush);
      const QVector3D end(trail_[index].x() + static_cast<float>(std::cos(yaw) * 0.12),
                          trail_[index].y() + static_cast<float>(std::sin(yaw) * 0.12), 0.01F);
      const QVector3D left(trail_[index].x() + static_cast<float>(std::cos(yaw + 2.56) * 0.03),
                           trail_[index].y() + static_cast<float>(std::sin(yaw + 2.56) * 0.03), 0.01F);
      const QVector3D right(trail_[index].x() + static_cast<float>(std::cos(yaw - 2.56) * 0.03),
                            trail_[index].y() + static_cast<float>(std::sin(yaw - 2.56) * 0.03), 0.01F);
      draw_line(painter, trail_[index], end, QColor(80, 220, 255, 170), 1.4);
      draw_line(painter, end, left, QColor(80, 220, 255, 170), 1.4);
      draw_line(painter, end, right, QColor(80, 220, 255, 170), 1.4);
    }
  }
}

void SceneView::draw_logs(QPainter& painter) const {
  if (!enabled("logs")) {
    return;
  }
  const auto logs = model_.logs();
  if (logs.empty()) {
    return;
  }
  QFont font("Menlo");
  font.setStyleHint(QFont::Monospace);
  font.setPixelSize(10);
  painter.setFont(font);
  const int count = std::min<int>(6, static_cast<int>(logs.size()));
  const int line_height = 13;
  const int top = height() - 22 - count * line_height;
  painter.fillRect(QRect(10, top - 8, width() - 20, count * line_height + 12), QColor(8, 10, 14, 170));
  for (int i = 0; i < count; ++i) {
    const auto& log = logs[logs.size() - static_cast<std::size_t>(count - i)];
    QColor color(200, 205, 215);
    if (log.level >= 50) {
      color = QColor(255, 120, 255);
    } else if (log.level >= 40) {
      color = QColor(255, 110, 110);
    } else if (log.level >= 30) {
      color = QColor(255, 210, 110);
    } else if (log.level < 20) {
      color = QColor(140, 145, 155);
    }
    painter.setPen(color);
    const QString text = QString("[%1] [%2] %3")
                             .arg(log.level)
                             .arg(QString::fromStdString(log.name))
                             .arg(QString::fromStdString(log.msg).left(140));
    painter.drawText(16, top + i * line_height + 8, text);
  }
}

void SceneView::draw_hud(QPainter& painter) const {
  if (!enabled("status")) return;
  const auto pose = robot_pose();
  const auto scan = model_.scan();
  double nearest = std::numeric_limits<double>::infinity();
  if (scan) {
    for (float range : scan->ranges) {
      if (std::isfinite(range)) {
        nearest = std::min(nearest, static_cast<double>(range));
      }
    }
  }
  QString pose_text = QObject::tr("srf-viz.scene.robot_no_tf");
  if (pose) {
    const auto yaw = srf_engine::math::to_rpy(pose->pose.orientation).yaw;
    pose_text = QObject::tr("srf-viz.scene.pose_x_y_z_yaw")
                    .arg(pose->pose.position.x, 0, 'f', 2)
                    .arg(pose->pose.position.y, 0, 'f', 2)
                    .arg((model_.pose_in_fixed("base_link").value_or(*pose)).pose.position.z, 0, 'f', 2)  // 높이는 몸 (base_link) — base_footprint 는 바닥이다
                    .arg(yaw * 180.0 / kPi, 0, 'f', 0);
  }
  QStringList lines;
  lines << "srf viz";
  lines << QObject::tr("srf-viz.scene.fixed_follow_fps")
               .arg(QString::fromStdString(model_.fixed_frame()))
               .arg(follow_ ? QObject::tr("srf-viz.common.on") : QObject::tr("srf-viz.common.off"))
               .arg(fps_, 0, 'f', 1);
  lines << pose_text;
  lines << QObject::tr("srf-viz.scene.nearest_scan_m")
               .arg(std::isfinite(nearest) ? QString::number(nearest, 'f', 2) : QString("-"));
  if (const auto map = model_.map()) {
    lines << QObject::tr("srf-viz.scene.map_x").arg(map->info.width).arg(map->info.height);
  } else {
    lines << QObject::tr("srf-viz.scene.map");
  }
  QFont font("Menlo");
  font.setStyleHint(QFont::Monospace);
  font.setPixelSize(11);
  painter.setFont(font);
  const int line_height = 15;
  painter.fillRect(QRect(10, 10, 330, static_cast<int>(lines.size()) * line_height + 14), QColor(8, 10, 14, 175));
  painter.setPen(QColor(225, 230, 240));
  for (int i = 0; i < lines.size(); ++i) {
    painter.drawText(18, 26 + i * line_height, lines[i]);
  }
}

void SceneView::paintEvent(QPaintEvent* event) {
  (void)event;
  QPainter painter(this);
  painter.setRenderHint(QPainter::Antialiasing, true);
  painter.fillRect(rect(), QColor("#080b10"));
  update_camera();
  compute_matrix();

  if (enabled("grid")) {
    draw_grid(painter);
  }
  draw_map(painter);
  if (enabled("global_costmap")) {
    draw_costmap(painter, model_.global_costmap(), global_costmap_image_, global_costmap_cached_, "global costmap");
    draw_voxels(painter, model_.global_costmap_voxels(), global_voxels_);
  }
  if (enabled("local_costmap")) {
    draw_costmap(painter, model_.local_costmap(), local_costmap_image_, local_costmap_cached_, "local costmap");
    draw_voxels(painter, model_.local_costmap_voxels(), local_voxels_);
  }
  if (const auto map = map_in_fixed()) {
    QMatrix4x4 pose;
    pose.translate(static_cast<float>(map->translation.x), static_cast<float>(map->translation.y), static_cast<float>(map->translation.z));
    pose.rotate(QQuaternion(static_cast<float>(map->rotation.w), static_cast<float>(map->rotation.x), static_cast<float>(map->rotation.y), static_cast<float>(map->rotation.z)));
    for (const SceneView* view : {shown_.data(), static_cast<const SceneView*>(this)}) {
      if (view == nullptr) continue;
      for (const auto& underlay : view->underlays_) {
        painter.save();
        underlay(painter, matrix_ * pose);
        painter.restore();
      }
    }
  }
  if (draws("plan")) {
    draw_path(painter, model_.plan(), QColor(80, 235, 130, 230));
  }
  if (draws("local_plan")) {
    draw_path(painter, model_.local_plan(), QColor(255, 220, 90, 220));
  }
  draw_trail(painter);
  if (draws("axes")) {
    draw_axes(painter);
  }
  if (draws("joint_axes")) {
    draw_joint_axes(painter);
  }
  if (draws("model")) {
    draw_robot(painter);
  }
  for (const auto& ghost : ghosts_) {
    auto parts = model_.robot_model().visuals([&ghost](const std::string& link) {
      const auto found = ghost.links.find(link);
      return found == ghost.links.end() ? std::nullopt : std::optional(found->second);
    });
    for (auto& part : parts) part.color = ghost.color;
    draw_parts(painter, parts, 102);
  }
  draw_arm_preview(painter);
  if (draws("scan")) {
    draw_scan(painter);
  }
  if (draws("imu")) {
    draw_imu(painter);
  }
  draw_odometry_arrows(painter);
  draw_waypoints(painter);
  draw_goal(painter);
  if (const auto map = map_in_fixed()) {
    const auto at = [this, &map](double x, double y, double z) -> std::optional<QPointF> {
      const srf_engine::msgs::Vector3 p = srf_engine::math::apply(*map, srf_engine::msgs::Vector3{x, y, z});
      const Projected projected = project(QVector3D(static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z)));
      return projected.visible ? std::optional<QPointF>(projected.point) : std::nullopt;
    };
    for (const SceneView* view : {shown_.data(), static_cast<const SceneView*>(this)}) {
      if (view == nullptr) continue;
      for (const auto& overlay : view->overlays_) {
        painter.save();
        overlay(painter, at);
        painter.restore();
      }
    }
  }
  draw_tool_preview(painter);
  draw_logs(painter);

  ++frame_count_;
  const qint64 elapsed = fps_clock_.elapsed();
  if (elapsed >= 1000) {
    fps_ = frame_count_ * 1000.0 / static_cast<double>(elapsed);
    frame_count_ = 0;
    fps_clock_.restart();
  }
  draw_hud(painter);
  draw_app_readout(painter, model_);
  model_.robot_model().draw_note(painter, rect());
}

void SceneView::add_overlay(Overlay overlay) {
  if (overlay) overlays_.push_back(std::move(overlay));
}

void SceneView::add_underlay(Underlay underlay) {
  if (underlay) underlays_.push_back(std::move(underlay));
}

void SceneView::pick_point(Pick pick) {
  if (pick_) std::exchange(pick_, nullptr)(std::nullopt);
  pick_ = std::move(pick);
  setCursor(pick_ ? Qt::CrossCursor : Qt::ArrowCursor);
}

void SceneView::set_goal(std::optional<GoalMarker> goal) {
  goal_ = goal;
  goal_drag_ = 0;
  emit goal_draft_changed();
  update();
}

std::optional<srf_engine::msgs::Transform> SceneView::map_in_fixed() const {
  if (model_.fixed_frame() == "map") {
    return srf_engine::math::kIdentity;
  }
  if (const auto transform = model_.transform_in_fixed("map")) {
    return transform->transform;
  }
  return std::nullopt;
}

// 주행 목표: 그 높이에 점 (높이 없는 목표는 0.5 m 에 보인다), 바닥까지 기둥, 도착 방향 화살표. 아직 안 보낸 목표는 주황
void SceneView::draw_goal(QPainter& painter) const {
  const auto map = map_in_fixed();
  if (!goal_ || !map) {
    return;
  }
  const srf_engine::msgs::Vector3 p = srf_engine::math::apply(*map, srf_engine::msgs::Vector3{goal_->x, goal_->y, goal_->z > 0.01 ? goal_->z : 0.5});
  const double yaw = goal_->yaw + srf_engine::math::yaw_of(map->rotation);
  const QColor color = goal_->draft ? QColor(255, 179, 107) : QColor(84, 209, 140);
  const auto at = [&](double forward, double side) {
    return QVector3D(static_cast<float>(p.x + std::cos(yaw) * forward - std::sin(yaw) * side),
                     static_cast<float>(p.y + std::sin(yaw) * forward + std::cos(yaw) * side), static_cast<float>(p.z));
  };
  const QVector3D top = at(0.0, 0.0);
  draw_line(painter, QVector3D(top.x(), top.y(), 0.0F), top, color, 2.0);
  draw_line(painter, top, at(0.6, 0.0), color, 3.0);
  draw_line(painter, at(0.6, 0.0), at(0.48, 0.07), color, 3.0);
  draw_line(painter, at(0.6, 0.0), at(0.48, -0.07), color, 3.0);
  if (const Projected dot = project(top); dot.visible) {
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawEllipse(dot.point, goal_->draft ? 6.0 : 4.0, goal_->draft ? 6.0 : 4.0);
    painter.setBrush(Qt::NoBrush);
  }
  draw_label(painter, top, QString("%1 m%2").arg(goal_->z, 0, 'f', 2).arg(goal_->draft ? " · " + QObject::tr("srf-viz.scene.go_sends_it") : QString()),
             QColor(201, 212, 227));
}

// 높이 층 costmap (<name>/costmap_voxels): 그 높이에 색 점.
// shortcut: CPU (QPainter) 로 점마다 투영한다, 점이 많아 느려지면 OpenGL 로 옮긴다
void SceneView::draw_voxels(QPainter& painter, const std::shared_ptr<const srf_engine::msgs::PointCloud2>& cloud, VoxelCache& cache) const {
  if (!cloud) {
    return;
  }
  if (cloud != cache.cloud) {
    cache.cloud = cloud;
    cache.points.clear();
    cache.colors.clear();
    (void)srf_engine::read_cloud(*cloud, cache.points, cache.colors);
  }
  const auto frame = model_.transform_in_fixed(cloud->header.frame_id);
  if (!frame) {
    return;
  }
  // 웹 (navigation.ts drawVoxels3d) 과 같은 모양: 장애물 (점의 16 번째 바이트 ≥ 254) 은 불투명한 자홍 껍질 — 지붕 (255) 은 밝게, 팽창은 그 둘레의 옅은 안개 (비용이 낮을수록 옅다).
  // 안개를 먼저 그려 껍질이 위에 온다. shortcut: 깊이 정렬이 없어 뒤쪽 껍질이 앞 것 위에 그려질 수 있다, OpenGL 로 옮길 때 고친다
  const std::size_t step = cloud->point_step;
  if (step < 16 || cloud->data.size() < cache.points.size() * step) {
    return;
  }
  std::map<QRgb, QList<QPointF>> haze, shell;  // 같은 색끼리 한 번에
  for (std::size_t index = 0; index < cache.points.size(); ++index) {
    const auto& point = cache.points[index];
    const srf_engine::msgs::Vector3 fixed = srf_engine::math::apply(frame->transform, srf_engine::msgs::Vector3{point[0], point[1], point[2]});
    const Projected projected = project(QVector3D(static_cast<float>(fixed.x), static_cast<float>(fixed.y), static_cast<float>(fixed.z)));
    if (!projected.visible) {
      continue;
    }
    const int kind = std::max<int>(1, cloud->data[index * step + 15]);
    if (kind >= 254) {
      shell[kind == 255 ? qRgb(255, 70, 225) : qRgb(165, 45, 145)] << projected.point;
    } else if (kind == 253) {
      haze[qRgba(0, 230, 255, 70)] << projected.point;
    } else {
      const int level = kind * 4 / 253;  // 0 ~ 3
      haze[qRgba(255, 120 + 25 * level, 40, 12 + 22 * level)] << projected.point;
    }
  }
  for (const auto& [rgba, points] : haze) {
    painter.setPen(QPen(QColor::fromRgba(rgba), 7.0 * point_scale_, Qt::SolidLine, Qt::RoundCap));
    painter.drawPoints(points.constData(), static_cast<int>(points.size()));
  }
  for (const auto& [rgb, points] : shell) {
    painter.setPen(QPen(QColor(rgb), 5.0 * point_scale_));
    painter.drawPoints(points.constData(), static_cast<int>(points.size()));
  }
}

void SceneView::draw_waypoints(QPainter& painter) const {
  if (waypoints_.empty()) {
    return;
  }
  const bool fixed_is_map = model_.fixed_frame() == "map";
  std::optional<srf_engine::msgs::TransformStamped> transform;
  if (!fixed_is_map) {
    transform = model_.transform_in_fixed("map");
    if (!transform) {
      return;
    }
  }
  const double offset = transform ? srf_engine::math::yaw_of(transform->transform.rotation) : 0.0;
  for (std::size_t index = 0; index < waypoints_.size(); ++index) {
    const auto& [wx, wy, wyaw] = waypoints_[index];
    srf_engine::msgs::Vector3 point{wx, wy, 0.04};
    if (transform) {
      point = srf_engine::math::apply(transform->transform, point);
    }
    const double yaw = wyaw + offset;
    const QVector3D origin(static_cast<float>(point.x), static_cast<float>(point.y), 0.04F);
    const QVector3D end(static_cast<float>(point.x + std::cos(yaw) * 0.20),
                        static_cast<float>(point.y + std::sin(yaw) * 0.20), 0.04F);
    const QVector3D left(static_cast<float>(point.x + std::cos(yaw + 2.55) * 0.03),
                         static_cast<float>(point.y + std::sin(yaw + 2.55) * 0.03), 0.04F);
    const QVector3D right(static_cast<float>(point.x + std::cos(yaw - 2.55) * 0.03),
                          static_cast<float>(point.y + std::sin(yaw - 2.55) * 0.03), 0.04F);
    const Projected marker = project(origin);
    if (marker.visible) {
      painter.setBrush(QColor(255, 205, 70, 230));
      painter.drawEllipse(marker.point, 3.0, 3.0);
      painter.setBrush(Qt::NoBrush);
    }
    draw_line(painter, origin, end, QColor(255, 205, 70, 230), 1.6);
    draw_line(painter, end, left, QColor(255, 205, 70, 230), 1.6);
    draw_line(painter, end, right, QColor(255, 205, 70, 230), 1.6);
    draw_label(painter, origin, QString("#%1").arg(index + 1), QColor(255, 235, 150));
  }
}

void SceneView::set_arm_preview(ArmPreview preview) {
  arm_preview_ = std::move(preview);
  handle_.turns = arm_preview_.turns;
  update();
}

std::optional<TipHandle::Eye> SceneView::eye(const std::string& frame) const {
  const auto base = model_.transform_in_fixed(frame);
  if (!base) return std::nullopt;
  const double cy = std::cos(camera_.yaw), sy = std::sin(camera_.yaw), cp = std::cos(camera_.pitch), sp = std::sin(camera_.pitch);
  const auto seen = [turn = srf_engine::math::conjugate(base->transform.rotation)](double x, double y, double z) { return srf_engine::math::rotate(turn, {x, y, z}); };
  return TipHandle::Eye{[this, base = base->transform](const srf_engine::msgs::Vector3& point) -> std::optional<QPointF> {
    const srf_engine::msgs::Vector3 p = srf_engine::math::apply(base, point);
    const Projected at = project(QVector3D(static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z)));
    return at.visible ? std::optional(at.point) : std::nullopt;
  }, seen(-sy, cy, 0.0), seen(-cy * sp, -sy * sp, cp), seen(-cy * cp, -sy * cp, -sp)};
}

void SceneView::clear_arm_preview() {
  arm_preview_ = {};
  update();
}

void SceneView::draw_arm_preview(QPainter& painter) const {
  if (!arm_preview_.active) {
    return;
  }
  const auto base = model_.transform_in_fixed("base_link");
  if (!base) {
    return;
  }
  const auto to_fixed = [&](const srf_engine::msgs::Vector3& point) {
    const srf_engine::msgs::Vector3 moved = srf_engine::math::apply(base->transform, point);
    return QVector3D(static_cast<float>(moved.x), static_cast<float>(moved.y), static_cast<float>(moved.z));
  };

  // 유령 팔: 계획 · 미리보기 자세의 링크를 같은 메시로 비쳐 보인다
  const auto posed = model_.robot_model().posed_links(arm_preview_.links);
  auto ghost = model_.robot_model().visuals([&](const std::string& link) -> std::optional<srf_engine::msgs::Transform> {
    const auto found = posed.find(link);
    return found == posed.end() ? std::nullopt : std::optional(srf_engine::math::compose(base->transform, found->second));
  });
  for (auto& part : ghost) part.color = QColor(106, 169, 255);
  draw_parts(painter, ghost, 90);

  for (const auto& [box, size] : arm_preview_.touch_boxes)
    draw_box(painter, srf_engine::math::compose(base->transform, box), size, QColor(255, 179, 107, 36), QColor(255, 179, 107, 230));

  const QColor arm_color(90, 205, 255, 220);
  const QColor joint_color(190, 235, 255, 245);
  std::optional<QVector3D> previous;
  for (const auto& link : arm_preview_.links) {
    const QVector3D point = to_fixed(link.translation);
    if (previous) {
      draw_line(painter, *previous, point, arm_color, 4.0);
    }
    draw_line(painter, point - QVector3D(0.012F, 0.0F, 0.0F), point + QVector3D(0.012F, 0.0F, 0.0F),
              joint_color, 2.0);
    draw_line(painter, point - QVector3D(0.0F, 0.012F, 0.0F), point + QVector3D(0.0F, 0.012F, 0.0F),
              joint_color, 2.0);
    previous = point;
  }
  const QVector3D tcp = to_fixed(arm_preview_.tcp);
  if (previous) {
    draw_line(painter, *previous, tcp, arm_color, 4.0);
  }
  // TCP 프레임(빨강=x, 초록=y, 파랑=z)
  if (!arm_preview_.links.empty()) {
    const srf_engine::msgs::Transform& tip = arm_preview_.links.back();
    const auto axis = [&](const srf_engine::msgs::Vector3& local) {
      return to_fixed(srf_engine::math::apply(tip, local));
    };
    draw_line(painter, tcp, axis({0.05, 0.0, 0.0}), QColor(255, 95, 95, 240), 2.2);
    draw_line(painter, tcp, axis({0.0, 0.05, 0.0}), QColor(95, 235, 130, 240), 2.2);
    draw_line(painter, tcp, axis({0.0, 0.0, 0.05}), QColor(110, 165, 255, 240), 2.2);
  }

  if (arm_preview_.tcp_path.size() >= 2) {
    const std::size_t stride =
        std::max<std::size_t>(1, arm_preview_.tcp_path.size() / 400);
    QVector3D last = to_fixed(arm_preview_.tcp_path.front());
    for (std::size_t i = stride; i < arm_preview_.tcp_path.size(); i += stride) {
      const QVector3D point = to_fixed(arm_preview_.tcp_path[i]);
      draw_line(painter, last, point, QColor(80, 235, 150, 215), 2.0);
      last = point;
    }
    const QVector3D end = to_fixed(arm_preview_.tcp_path.back());
    draw_line(painter, last, end, QColor(80, 235, 150, 215), 2.0);
    draw_label(painter, end, QString("TCP path (%1)").arg(arm_preview_.tcp_path.size()),
               QColor(135, 245, 175));
  }

  if (arm_preview_.target && moveit_interactive_) {
    if (const auto seen = eye("base_link")) handle_.draw(painter, *seen, *arm_preview_.target, arm_preview_.grip, handle_held_ ? handle_held_ : handle_over_, arm_preview_.target_label);
  } else if (arm_preview_.target) {
    const srf_engine::msgs::Transform& target = *arm_preview_.target;
    const QVector3D origin = to_fixed(target.translation);
    const auto axis = [&](const srf_engine::msgs::Vector3& local) {
      return to_fixed(srf_engine::math::apply(target, local));
    };
    draw_line(painter, origin, axis({0.055, 0.0, 0.0}), QColor(255, 100, 100, 250), 2.6);
    draw_line(painter, origin, axis({0.0, 0.055, 0.0}), QColor(100, 245, 140, 250), 2.6);
    draw_line(painter, origin, axis({0.0, 0.0, 0.055}), QColor(120, 175, 255, 250), 2.6);
    draw_line(painter, origin - QVector3D(0.012F, 0.0F, 0.0F), origin + QVector3D(0.012F, 0.0F, 0.0F),
              QColor(255, 220, 90, 250), 2.0);
    draw_line(painter, origin - QVector3D(0.0F, 0.012F, 0.0F), origin + QVector3D(0.0F, 0.012F, 0.0F),
              QColor(255, 220, 90, 250), 2.0);
    draw_line(painter, origin - QVector3D(0.0F, 0.0F, 0.012F), origin + QVector3D(0.0F, 0.0F, 0.012F),
              QColor(255, 220, 90, 250), 2.0);
    // 인터랙티브 마커처럼 잡기 쉬운 링
    const QColor ring_color(255, 220, 90, 180);
    std::optional<QVector3D> ring_previous;
    for (int segment = 0; segment <= 28; ++segment) {
      const double angle = 2.0 * kPi * static_cast<double>(segment) / 28.0;
      const srf_engine::msgs::Vector3 local{0.042 * std::cos(angle), 0.042 * std::sin(angle), 0.0};
      const QVector3D point = to_fixed(srf_engine::math::apply(target, local));
      if (ring_previous) {
        draw_line(painter, *ring_previous, point, ring_color, 1.6);
      }
      ring_previous = point;
    }
    draw_label(painter, origin + QVector3D(0.0F, 0.0F, 0.035F), "TCP target", QColor(255, 225, 120));
  }
}

void SceneView::draw_tool_preview(QPainter& painter) const {
  if (!tool_dragging_ || !tool_start_ground_ || !tool_current_ground_ || tool_.empty()) {
    return;
  }
  QColor color(80, 235, 145, 240);
  if (tool_ == "goal") {
    color = QColor(255, 95, 205, 240);
  } else if (tool_ == "multi") {
    color = QColor(255, 210, 70, 240);
  }
  const QVector3D start = *tool_start_ground_;
  const double dx = static_cast<double>(tool_current_ground_->x() - start.x());
  const double dy = static_cast<double>(tool_current_ground_->y() - start.y());
  const double distance = std::hypot(dx, dy);
  const double yaw = distance > 0.03 ? std::atan2(dy, dx) : 0.0;
  const double length = std::max(0.6, distance);
  const QVector3D end(start.x() + static_cast<float>(std::cos(yaw) * length),
                      start.y() + static_cast<float>(std::sin(yaw) * length), 0.03F);
  draw_line(painter, start, end, color, 4.0);
  const double kHead = std::min(0.04, 0.08 * length);
  const QVector3D head_left(start.x() + static_cast<float>(std::cos(yaw + 2.55) * kHead),
                            start.y() + static_cast<float>(std::sin(yaw + 2.55) * kHead), 0.03F);
  const QVector3D head_right(start.x() + static_cast<float>(std::cos(yaw - 2.55) * kHead),
                             start.y() + static_cast<float>(std::sin(yaw - 2.55) * kHead), 0.03F);
  draw_line(painter, end, head_left, color, 4.0);
  draw_line(painter, end, head_right, color, 4.0);
  const Projected center = project(QVector3D(start.x(), start.y(), 0.03F));
  if (center.visible) {
    painter.setPen(QPen(color, 2.0));
    painter.setBrush(QColor(color.red(), color.green(), color.blue(), 55));
    painter.drawEllipse(center.point, 7.0, 7.0);
    painter.setBrush(Qt::NoBrush);
  }
}

void SceneView::mousePressEvent(QMouseEvent* event) {
  setFocus(Qt::MouseFocusReason);
  last_mouse_ = event->position().toPoint();
  if (event->button() == Qt::LeftButton && pick_) {
    const auto map = map_in_fixed();
    const auto ground = screen_to_ground(event->position().toPoint());
    if (map && ground) {
      const srf_engine::msgs::Vector3 p = srf_engine::math::apply(srf_engine::math::inverse(*map), srf_engine::msgs::Vector3{ground->x(), ground->y(), 0.0});
      unsetCursor();
      std::exchange(pick_, nullptr)(QPointF(p.x, p.y));
      return;
    }
  }
  if (const auto eye = event->button() == Qt::LeftButton && moveit_interactive_ && arm_preview_.target ? this->eye("base_link") : std::nullopt) {
    if ((handle_held_ = handle_.pick(*eye, *arm_preview_.target, arm_preview_.grip, event->position()))) {
      emit moveit_target_dragged(*arm_preview_.target, false);  // what is seen is what is dragged, also when another screen gave the target
      return;
    }
  }
  if (const auto map = map_in_fixed(); map && event->button() == Qt::LeftButton && (goal_ || tool_ == "goal")) {
    if (goal_) {  // 표식을 잡았다: 옮기기 · Shift 높이 · Ctrl 방향
      const srf_engine::msgs::Vector3 p = srf_engine::math::apply(*map, srf_engine::msgs::Vector3{goal_->x, goal_->y, goal_->z > 0.01 ? goal_->z : 0.5});
      const Projected mark = project(QVector3D(static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z)));
      if (mark.visible && std::hypot(mark.point.x() - event->position().x(), mark.point.y() - event->position().y()) < 14.0) {
        goal_drag_ = (event->modifiers() & Qt::ShiftModifier) != 0 ? 'z' : (event->modifiers() & Qt::ControlModifier) != 0 ? 'y' : 'p';
        goal_->draft = true;
        emit goal_draft_changed();
        update();
        return;
      }
    }
    if (tool_ == "goal" && !(goal_ && goal_->draft)) {  // 누른 곳 = 로봇의 지금 높이 평면 위의 자리, 끌면 방향. 놓아 둔 목표가 있으면 표식만 잡힌다
      const auto app = model_.pose_in_fixed("base_link");  // 몸의 높이 (base_footprint 는 바닥이다)
      if (const auto at = screen_to_plane(last_mouse_, app ? static_cast<float>(app->pose.position.z) : 0.0F)) {
        const srf_engine::msgs::Vector3 m = srf_engine::math::apply(srf_engine::math::inverse(*map), srf_engine::msgs::Vector3{at->x(), at->y(), at->z()});
        goal_ = GoalMarker{m.x, m.y, std::max(0.0, m.z), 0.0, true};
        goal_drag_ = 'y';
        emit goal_draft_changed();
        update();
        return;
      }
    }
  }
  if (event->button() == Qt::LeftButton && !tool_.empty() && tool_ != "goal") {
    tool_dragging_ = true;
    tool_start_ = last_mouse_;
    tool_start_ground_ = screen_to_ground(tool_start_);
    tool_current_ground_ = tool_start_ground_;
    return;
  }
  const bool shift = (event->modifiers() & Qt::ShiftModifier) != 0;
  if (event->button() == Qt::LeftButton && !shift) {
    orbiting_ = true;
  } else if (event->button() == Qt::LeftButton || event->button() == Qt::RightButton || event->button() == Qt::MiddleButton) {
    panning_ = true;
  }
}

void SceneView::mouseMoveEvent(QMouseEvent* event) {
  const QPoint current = event->position().toPoint();
  const QPoint delta = current - last_mouse_;
  last_mouse_ = current;
  if (const auto eye = moveit_interactive_ && arm_preview_.target ? this->eye("base_link") : std::nullopt) {
    if (handle_held_ && handle_held_->kind == TipHandle::Kind::Finger) {
      if (!arm_preview_.grip) return;
      arm_preview_.grip->open = handle_.open(*eye, *arm_preview_.target, *arm_preview_.grip, handle_held_->which, delta);
      update();
      emit moveit_grip_dragged(arm_preview_.grip->open);
      return;
    }
    if (handle_held_) {
      arm_preview_.target = handle_.drag(*eye, *arm_preview_.target, *handle_held_, current - delta, current);
      update();
      emit moveit_target_dragged(*arm_preview_.target, handle_held_->kind == TipHandle::Kind::Ring);
      return;
    }
    if (const auto over = event->buttons() == Qt::NoButton ? handle_.pick(*eye, *arm_preview_.target, arm_preview_.grip, event->position()) : std::nullopt; over != handle_over_) {
      handle_over_ = over;
      setCursor(over ? Qt::OpenHandCursor : Qt::ArrowCursor);
      update();
    }
  } else if (handle_held_) {
    return;
  }
  if (goal_drag_ != 0 && goal_) {
    const auto map = map_in_fixed();
    if (!map) {
      return;
    }
    if (goal_drag_ == 'z') {
      goal_->z = std::clamp(goal_->z - static_cast<double>(delta.y()) * camera_.distance * 0.0015, 0.0, 10.0);
    } else {
      const srf_engine::msgs::Vector3 p = srf_engine::math::apply(*map, srf_engine::msgs::Vector3{goal_->x, goal_->y, goal_->z > 0.01 ? goal_->z : 0.5});
      if (const auto at = screen_to_plane(current, static_cast<float>(p.z))) {
        const srf_engine::msgs::Vector3 m = srf_engine::math::apply(srf_engine::math::inverse(*map), srf_engine::msgs::Vector3{at->x(), at->y(), at->z()});
        if (goal_drag_ == 'p') {
          goal_->x = m.x;
          goal_->y = m.y;
        } else if (std::hypot(m.x - goal_->x, m.y - goal_->y) > 0.05) {
          goal_->yaw = std::atan2(m.y - goal_->y, m.x - goal_->x);
        }
      }
    }
    update();
    return;
  }
  if (tool_dragging_) {
    tool_current_ground_ = screen_to_ground(current);
    update();
    return;
  }
  if (orbiting_) {
    camera_.yaw -= delta.x() * 0.008;
    camera_.pitch = std::clamp(camera_.pitch + delta.y() * 0.008, 0.08, 1.5);
    update();
  } else if (panning_) {
    const double scale = camera_.distance * 0.0016;
    const QVector3D right(static_cast<float>(-std::sin(camera_.yaw)), static_cast<float>(std::cos(camera_.yaw)), 0.0F);
    const QVector3D forward(static_cast<float>(-std::cos(camera_.yaw)), static_cast<float>(-std::sin(camera_.yaw)), 0.0F);
    // 좌우는 그대로, 위아래는 반대로: 마우스를 아래로 끌면 화면도 아래로 (RViz pan과 같은 방향)
    camera_.target -= right * static_cast<float>(delta.x() * scale);
    camera_.target += forward * static_cast<float>(delta.y() * scale);
    if (follow_) {
      follow_target_ = camera_.target;
    }
    update();
  }
}

void SceneView::mouseReleaseEvent(QMouseEvent* event) {
  if (handle_held_ && event->button() == Qt::LeftButton) {
    handle_held_.reset();
    emit moveit_drag_finished();
    return;
  }
  if (goal_drag_ != 0) {  // 놓아도 보내지 않는다: 자리 · 높이 · 방향을 맞춘 뒤 Enter (goal_send_requested) 로 보낸다
    goal_drag_ = 0;
    emit goal_draft_changed();
    return;
  }
  if (tool_dragging_) {
    tool_dragging_ = false;
    const auto end_ground = screen_to_ground(event->position().toPoint());
    if (tool_start_ground_ && end_ground) {
      const double dx = end_ground->x() - tool_start_ground_->x();
      const double dy = end_ground->y() - tool_start_ground_->y();
      const double yaw = (dx * dx + dy * dy > 1e-4) ? std::atan2(dy, dx) : 0.0;
      emit tool_pose(static_cast<double>(tool_start_ground_->x()), static_cast<double>(tool_start_ground_->y()), yaw);
    }
    tool_current_ground_.reset();
    if (tool_ != "multi") {
      set_tool("");
    } else {
      update();
    }
    return;
  }
  orbiting_ = false;
  panning_ = false;
}

void SceneView::wheelEvent(QWheelEvent* event) {
  const double factor = std::exp(-event->angleDelta().y() / 600.0);
  camera_.distance = std::clamp(camera_.distance * factor, 0.4, 40.0);
  update();
}

void SceneView::keyPressEvent(QKeyEvent* event) {
  const int code = qwerty_key(event);
  if (event->isAutoRepeat()) {
    return;
  }
  switch (code) {
    case Qt::Key_F:
      set_follow(!follow_);
      return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
      if (goal_ && goal_->draft) {
        emit goal_send_requested();
      }
      return;
    case Qt::Key_C:
    case Qt::Key_R:
      reset_camera();
      return;
    case Qt::Key_Escape:
      if (pick_) {
        pick_point(nullptr);
        return;
      }
      window()->close();
      return;
    case Qt::Key_Delete:
      trail_.clear();
      update();
      return;
    default:
      QWidget::keyPressEvent(event);
      return;
  }
}

void SceneView::focusOutEvent(QFocusEvent* event) {
  (void)event;
  if (handle_held_) {
    handle_held_.reset();
    emit moveit_drag_finished();
  }
  orbiting_ = false;
  panning_ = false;
}

void SceneView::leaveEvent(QEvent* event) {
  (void)event;
}

}  // namespace srf_viz::qt
