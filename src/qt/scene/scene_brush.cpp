#include "scene/scene_brush.hpp"

#include <QFont>
#include <QPainter>
#include <QPolygonF>
#include <QString>

#include <cmath>
#include <cstddef>

#include "scene/scene_camera.hpp"
#include "scene/vectors.hpp"
#include "srf_engine/math.hpp"

namespace srf_viz::qt::scene {

void SceneBrush::draw_line(const QVector3D& a, const QVector3D& b, const QColor& color, double width) const {
  // the part behind the eye is cut off, the rest of the line stays
  QVector4D from = camera_.matrix() * QVector4D(a, 1.0F), to = camera_.matrix() * QVector4D(b, 1.0F);
  const float near_from = from.z() + from.w(), near_to = to.z() + to.w();
  if (near_from <= 0.0F && near_to <= 0.0F) return;
  if (near_from <= 0.0F) from += (to - from) * (near_from / (near_from - near_to) + 1e-4F);
  else if (near_to <= 0.0F) to += (from - to) * (near_to / (near_to - near_from) + 1e-4F);
  if (from.w() <= 1e-6F || to.w() <= 1e-6F) return;
  painter_.setPen(QPen(color, width));
  painter_.drawLine(camera_.on_screen(from), camera_.on_screen(to));
}

void SceneBrush::draw_polyline(const std::vector<QVector3D>& points, const QColor& color, double width) const {
  QPolygonF line;
  for (const auto& point : points)
    if (const auto at = camera_.project(point)) line << *at;
  painter_.setPen(QPen(color, width));
  painter_.drawPolyline(line);
}

void SceneBrush::draw_dot(const QVector3D& at, double radius, const QColor& color) const {
  const auto middle = camera_.project(at);
  if (!middle) return;
  painter_.setBrush(color);
  painter_.drawEllipse(*middle, radius, radius);
  painter_.setBrush(Qt::NoBrush);
}

void SceneBrush::draw_face(const std::vector<QVector3D>& points, const QColor& fill, const QColor& outline) const {
  QPolygonF polygon;
  for (const auto& point : points) {
    const auto at = camera_.project(point);
    if (!at) return;
    polygon << *at;
  }
  painter_.setBrush(fill);
  painter_.setPen(QPen(outline, 1.0));
  painter_.drawPolygon(polygon);
  painter_.setBrush(Qt::NoBrush);
}

void SceneBrush::draw_box(const srf_engine::msgs::Transform& transform, const std::array<double, 3>& size, const QColor& fill, const QColor& outline) const {
  std::array<QVector3D, 8> corners;  // (x, y, z) = (-,-,-), (-,-,+), (-,+,-), (-,+,+), (+,-,-), (+,-,+), (+,+,-), (+,+,+)
  for (std::size_t i = 0; i < corners.size(); ++i)
    corners[i] = vector_of(srf_engine::math::apply(transform, srf_engine::msgs::Vector3{(i & 4 ? size[0] : -size[0]) / 2.0, (i & 2 ? size[1] : -size[1]) / 2.0, (i & 1 ? size[2] : -size[2]) / 2.0}));
  constexpr std::size_t kFaces[6][4] = {{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}};  // x- x+ y- y+ z- z+
  for (const auto& face : kFaces) draw_face({corners[face[0]], corners[face[1]], corners[face[2]], corners[face[3]]}, fill, outline);
}

void SceneBrush::draw_axes(const srf_engine::msgs::Transform& frame, double length, const std::array<QColor, 3>& colors, double width) const {
  const QVector3D origin = vector_of(frame.translation);
  const std::array<srf_engine::msgs::Vector3, 3> axes{{{length, 0.0, 0.0}, {0.0, length, 0.0}, {0.0, 0.0, length}}};
  for (std::size_t i = 0; i < axes.size(); ++i) draw_line(origin, origin + vector_of(srf_engine::math::rotate(frame.rotation, axes[i])), colors[i], width);
}

void SceneBrush::draw_yaw_arrow(const QVector3D& origin, const srf_engine::msgs::Quaternion& orientation, double length, const QColor& color) const {
  const auto yaw = srf_engine::math::yaw_of(orientation);
  const auto away = [](double angle, double by) { return QVector3D(static_cast<float>(std::cos(angle) * by), static_cast<float>(std::sin(angle) * by), 0.0F); };
  const QVector3D tip = origin + away(yaw, length);
  draw_line(origin, tip, color, 2.0);
  for (const double offset : {2.6, -2.6}) draw_line(tip, tip + away(yaw + offset, 0.25 * length), color, 2.0);
}

void SceneBrush::draw_needle(const QVector3D& from, double yaw, double length, const QColor& color, double width, double head) const {
  const QVector3D end = from + QVector3D(static_cast<float>(std::cos(yaw) * length), static_cast<float>(std::sin(yaw) * length), 0.0F);
  if (const auto start = camera_.project(from), tip = camera_.project(end); start && tip && std::hypot(tip->x() - start->x(), tip->y() - start->y()) > 6.0) {
    const double way = std::atan2(tip->y() - start->y(), tip->x() - start->x());
    const auto corner = [&](double turn) { return *tip - head * QPointF(std::cos(way + turn), std::sin(way + turn)); };
    painter_.setPen(Qt::NoPen);
    painter_.setBrush(color);
    painter_.drawPolygon(QPolygonF{*tip, corner(-0.4), corner(0.4)});
    painter_.setBrush(Qt::NoBrush);
  }
  draw_line(from, end, color, width);
}

void SceneBrush::draw_label(const QVector3D& position, const QString& text, const QColor& color) const {
  const auto at = camera_.project(position);
  if (!at) return;
  QFont font("Helvetica");
  font.setPixelSize(10);
  painter_.setFont(font);
  painter_.setPen(color);
  painter_.drawText(*at + QPointF(3.0, -3.0), text);
}

}  // namespace srf_viz::qt::scene
