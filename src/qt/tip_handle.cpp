#include "srf_viz/qt/tip_handle.hpp"

#include <QColor>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>
#include <limits>

#include "srf_engine/math.hpp"

namespace srf_viz::qt {
namespace {

using srf_engine::math::kPi;
using srf_engine::msgs::Transform;
using srf_engine::msgs::Vector3;

constexpr double kHitPx = 12.0, kBallPx = 13.0, kFingerPx = 5.0;
constexpr double kStep = 0.05;  // m: how a direction runs on the screen is seen from a point so far along it
const std::array<QColor, 3> kColors{QColor(255, 107, 107), QColor(84, 209, 140), QColor(106, 169, 255)};
const QColor kFingerColor(255, 179, 107);

Vector3 add(const Vector3& a, const Vector3& b, double by = 1.0) { return {a.x + b.x * by, a.y + b.y * by, a.z + b.z * by}; }
double dot(const Vector3& a, const Vector3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vector3 unit(int axis) { return {axis == 0 ? 1.0 : 0.0, axis == 1 ? 1.0 : 0.0, axis == 2 ? 1.0 : 0.0}; }
Vector3 column(const Transform& tip, int axis) { return srf_engine::math::rotate(tip.rotation, unit(axis % 3)); }

double to_segment(QPointF at, QPointF a, QPointF b) {
  const QPointF d = b - a, p = at - a;
  const double length = QPointF::dotProduct(d, d), k = std::clamp(length > 0.0 ? QPointF::dotProduct(p, d) / length : 0.0, 0.0, 1.0);
  return std::hypot(p.x() - k * d.x(), p.y() - k * d.y());
}

void line(QPainter& painter, const std::vector<std::optional<QPointF>>& points, const QColor& color, double width) {
  painter.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap));
  for (std::size_t i = 1; i < points.size(); ++i)
    if (points[i - 1] && points[i]) painter.drawLine(*points[i - 1], *points[i]);
}

void head(QPainter& painter, QPointF from, QPointF to, const QColor& color, double size) {
  const double angle = std::atan2(to.y() - from.y(), to.x() - from.x());
  QPolygonF shape;
  for (const auto& [forth, side] : {std::pair{size, 0.0}, std::pair{-size * 0.55, size * 0.78}, std::pair{-size * 0.55, -size * 0.78}})
    shape << QPointF(to.x() + forth * std::cos(angle) - side * std::sin(angle), to.y() + forth * std::sin(angle) + side * std::cos(angle));
  painter.setPen(Qt::NoPen);
  painter.setBrush(color);
  painter.drawPolygon(shape);
}

void write(QPainter& painter, const QString& text, QPointF at, const QColor& color) {
  QFont font = painter.font();
  font.setPixelSize(12), font.setBold(true);
  QPainterPath path;
  path.addText(at, font, text);
  painter.strokePath(path, QPen(QColor(0, 0, 0, 187), 3.0));
  painter.fillPath(path, color);
}

}  // namespace

std::optional<TipHandle::Part> TipHandle::pick(const Eye& eye, const Transform& tip, const std::optional<Grip>& grip, QPointF at) const {
  const auto ball = eye.project(tip.translation);
  if (!ball) return std::nullopt;
  if (std::hypot(at.x() - ball->x(), at.y() - ball->y()) <= kBallPx) return Part{Kind::Ball, 0};
  std::optional<Part> best;
  double near = kHitPx;
  const auto look = [&](Part part, const Points& points, double half = 0.0) {
    for (std::size_t i = 1; i < points.size(); ++i) {
      const double far = points[i - 1] && points[i] ? to_segment(at, *points[i - 1], *points[i]) - half : std::numeric_limits<double>::infinity();
      if (far < near) near = far, best = part;
    }
  };
  if (grip)
    for (const int side : {1, -1}) look({Kind::Finger, side}, finger(eye, tip, *grip, side), kFingerPx);  // drawn over the rings, so it is taken before them
  for (int axis = 0; axis < 3; ++axis) look({Kind::Arrow, axis}, arrow(eye, tip, axis));
  for (int axis = 0; axis < 3; ++axis)
    if (turns[static_cast<std::size_t>(axis)]) look({Kind::Ring, axis}, ring(eye, tip, axis));
  return best;
}

Transform TipHandle::drag(const Eye& eye, const Transform& tip, Part part, QPointF from, QPointF to) const {
  const auto at = eye.project(tip.translation);
  if (!at || part.kind == Kind::Finger) return tip;
  Transform next = tip;
  if (part.kind == Kind::Ring) {
    double angle = std::atan2(to.y() - at->y(), to.x() - at->x()) - std::atan2(from.y() - at->y(), from.x() - at->x());
    angle = std::atan2(std::sin(angle), std::cos(angle));
    if (dot(column(tip, part.which), eye.away) <= 0.0) angle = -angle;
    next.rotation = srf_engine::math::normalize(srf_engine::math::multiply(tip.rotation, srf_engine::math::from_axis_angle(unit(part.which), angle)));
    return next;
  }
  const std::vector<Vector3> directions = part.kind == Kind::Arrow ? std::vector{unit(part.which)} : std::vector{eye.right, eye.up};
  for (const Vector3& direction : directions) next.translation = add(next.translation, direction, along(eye, tip, direction, to - from));
  return next;
}

double TipHandle::open(const Eye& eye, const Transform& tip, const Grip& grip, int side, QPointF by) const {
  return std::clamp(grip.open + side * along(eye, tip, column(tip, across), by), 0.0, grip.most);
}

void TipHandle::draw(QPainter& painter, const Eye& eye, const Transform& tip, const std::optional<Grip>& grip, std::optional<Part> lit, const QString& label) const {
  const auto at = eye.project(tip.translation);
  if (!at) return;
  painter.save();
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setBrush(Qt::NoBrush);
  const auto is = [&](Kind kind, int which = 0) { return lit == Part{kind, which}; };
  for (int axis = 0; axis < 3; ++axis)
    if (turns[static_cast<std::size_t>(axis)]) line(painter, ring(eye, tip, axis), kColors[static_cast<std::size_t>(axis)], is(Kind::Ring, axis) ? 5.0 : 2.0);
  for (int axis = 0; axis < 3; ++axis) {
    const Points points = arrow(eye, tip, axis);
    if (!points[0] || !points[1]) continue;
    line(painter, points, kColors[static_cast<std::size_t>(axis)], is(Kind::Arrow, axis) ? 6.0 : 3.0);
    head(painter, *points[0], *points[1], kColors[static_cast<std::size_t>(axis)], 9.0);
  }
  const double radius = is(Kind::Ball) ? kBallPx : kBallPx - 3.0;
  painter.setPen(Qt::NoPen);
  painter.setBrush(QColor(255, 220, 90));
  painter.drawEllipse(*at, radius, radius);
  write(painter, label, arrow(eye, tip, 2)[1].value_or(*at) + QPointF(10.0, -8.0), QColor(255, 225, 120));
  if (grip) {
    for (const int side : {1, -1}) {
      line(painter, finger(eye, tip, *grip, side), kFingerColor, is(Kind::Finger, side) ? 11.0 : 8.0);
      const auto middle = spot(eye, tip, *grip, side, 0.42, 0.0), out = spot(eye, tip, *grip, side, 0.42, 0.16);
      if (middle && out) head(painter, *middle, *out, kFingerColor, 7.0);
    }
    if (const auto end = spot(eye, tip, *grip, -1, 0.7, 0.1)) write(painter, grip->label, *end + QPointF(8.0, 14.0), kFingerColor);
  }
  painter.restore();
}

TipHandle::Points TipHandle::arrow(const Eye& eye, const Transform& tip, int axis) const {  // along the axes of the robot
  return {eye.project(add(tip.translation, unit(axis), 0.2 * size)), eye.project(add(tip.translation, unit(axis), size))};
}

TipHandle::Points TipHandle::ring(const Eye& eye, const Transform& tip, int axis) const {
  const Vector3 u = column(tip, axis + 1), v = column(tip, axis + 2);
  Points points;
  for (int i = 0; i <= 40; ++i) {
    const double angle = i / 40.0 * 2.0 * kPi, radius = 0.64 * size;
    points.push_back(eye.project(add(add(tip.translation, u, radius * std::cos(angle)), v, radius * std::sin(angle))));
  }
  return points;
}

TipHandle::Points TipHandle::finger(const Eye& eye, const Transform& tip, const Grip& grip, int side) const {
  return {spot(eye, tip, grip, side, 0.25, 0.0), spot(eye, tip, grip, side, 0.6, 0.0)};
}

// A closed gripper has its two fingers a little apart, to take hold of one
std::optional<QPointF> TipHandle::spot(const Eye& eye, const Transform& tip, const Grip& grip, int side, double forth, double out) const {
  return eye.project(add(add(tip.translation, column(tip, ahead), forth * size), column(tip, across), side * (grip.open + (0.12 + out) * size)));
}

double TipHandle::along(const Eye& eye, const Transform& tip, const Vector3& direction, QPointF by) const {
  const auto at = eye.project(tip.translation), end = eye.project(add(tip.translation, direction, kStep)), side = eye.project(add(tip.translation, eye.right, kStep));
  if (!at || !end || !side) return 0.0;
  const QPointF run = (*end - *at) / kStep, full = (*side - *at) / kStep;
  const double length = QPointF::dotProduct(run, run);
  return length < 0.02 * QPointF::dotProduct(full, full) ? 0.0 : QPointF::dotProduct(by, run) / length;  // it points at the eye: the mouse says nothing about it
}

}  // namespace srf_viz::qt
