#include "part_painter.hpp"

#include <QPainter>
#include <QQuaternion>
#include <QRectF>
#include <QVector3D>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <limits>
#include <thread>
#include <utility>

#include "srf_viz/core/point_boxes.hpp"

namespace srf_viz::qt {
namespace {

constexpr double kStill = 0.3;  // px: the noise of the joints of a robot that stands
constexpr double kNear = 0.05;  // m from the eye
constexpr std::size_t kPictures = 24;

QQuaternion turn_of(const RobotModel::Part& part) {
  const auto& q = part.transform.rotation;
  return QQuaternion(static_cast<float>(q.w), static_cast<float>(q.x), static_cast<float>(q.y), static_cast<float>(q.z));
}

}  // namespace

bool PartPainter::Seen::like(const Seen& other) const {
  if (solid != other.solid || rgb != other.rgb) return false;
  for (std::size_t i = 0; i < corners.size(); ++i)
    if (!(std::abs(corners[i].x() - other.corners[i].x()) < kStill && std::abs(corners[i].y() - other.corners[i].y()) < kStill)) return false;  // NaN is like nothing
  return true;
}

void PartPainter::draw(QPainter& painter, const std::vector<RobotModel::Part>& parts, const QMatrix4x4& matrix, QSize view, int alpha) {
  if (parts.empty()) return;
  std::vector<core::ScreenMatrix> screens;
  std::vector<Seen> seen;
  for (const auto& part : parts) seen.push_back(look_at(part, screens.emplace_back(screen_of(part, matrix, view))));
  auto picture = std::ranges::find_if(pictures_, [&](const Picture& old) { return old.view == view && std::ranges::equal(old.seen, seen, [](const Seen& a, const Seen& b) { return a.like(b); }); });
  if (picture == pictures_.end()) {
    const auto box = box_of(seen, view);
    auto image = box.isEmpty() ? QImage() : paint(parts, std::move(screens), box);
    if (pictures_.size() == kPictures) pictures_.pop_front();
    pictures_.push_back({view, std::move(seen), box, std::move(image)});
    picture = std::prev(pictures_.end());
  }
  if (picture->box.isEmpty()) return;
  painter.save();
  painter.setOpacity(alpha / 255.0);
  painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
  painter.drawImage(QRectF(picture->box), picture->image);
  painter.restore();
}

// camera × the pose of the part: the mesh stays in its own frame
core::ScreenMatrix PartPainter::screen_of(const RobotModel::Part& part, const QMatrix4x4& matrix, QSize view) {
  const auto& at = part.transform.translation;
  QMatrix4x4 pose;
  pose.translate(static_cast<float>(at.x), static_cast<float>(at.y), static_cast<float>(at.z));
  pose.rotate(turn_of(part));
  const QMatrix4x4 clip = matrix * pose;
  core::ScreenMatrix screen;
  for (int c = 0; c < 4; ++c) {
    const auto k = static_cast<std::size_t>(c);
    screen[0][k] = (clip(0, c) + clip(3, c)) * view.width() / 2.0;
    screen[1][k] = (clip(3, c) - clip(1, c)) * view.height() / 2.0;
    screen[2][k] = clip(3, c);
  }
  return screen;
}

PartPainter::Seen PartPainter::look_at(const RobotModel::Part& part, const core::ScreenMatrix& screen) {
  Seen seen{part.solid, part.color.rgb(), {}};
  const auto bounds = part.solid->bounds();
  for (std::size_t i = 0; bounds && i < seen.corners.size(); ++i) {
    std::array<double, 3> v{};
    for (std::size_t r = 0; r < 3; ++r) v[r] = screen[r][0] * (i & 1 ? bounds->second : bounds->first)[0] + screen[r][1] * (i & 2 ? bounds->second : bounds->first)[1] + screen[r][2] * (i & 4 ? bounds->second : bounds->first)[2] + screen[r][3];
    constexpr double kNone = std::numeric_limits<double>::quiet_NaN();
    seen.corners[i] = v[2] < kNear ? QPointF(kNone, kNone) : QPointF(v[0] / v[2], v[1] / v[2]);
  }
  return seen;
}

QRect PartPainter::box_of(const std::vector<Seen>& seen, QSize view) {
  const QRect all(QPoint(0, 0), view);
  QRectF area;
  for (const auto& part : seen) {
    if (part.solid->empty()) continue;
    for (const auto& corner : part.corners) {
      if (std::isnan(corner.x())) return all;  // it reaches the eye
      area |= QRectF(corner.x() - 1, corner.y() - 1, 2, 2);
    }
  }
  return area.toAlignedRect() & all;
}

QImage PartPainter::paint(const std::vector<RobotModel::Part>& parts, std::vector<core::ScreenMatrix> screens, const QRect& box) {
  // twice as wide and high, then made smaller: small screws and edges do not break into dots. Not when it covers nearly the whole view
  const int fine = box.width() * box.height() < 500000 ? 2 : 1;
  core::PointCanvas canvas(box.width() * fine, box.height() * fine);
  const QVector3D light = QVector3D(0.35F, -0.45F, 0.82F).normalized();
  std::atomic<std::size_t> next{0};
  const auto work = [&] {  // PointCanvas::put may be called by several threads
    for (std::size_t i = next++; i < parts.size(); i = next++) {
      auto& screen = screens[i];
      for (std::size_t c = 0; c < 4; ++c) screen[0][c] = fine * (screen[0][c] - box.x() * screen[2][c]), screen[1][c] = fine * (screen[1][c] - box.y() * screen[2][c]);
      const QVector3D local = turn_of(parts[i]).conjugated().rotatedVector(light);
      core::MeshLook look;
      look.paint = {parts[i].color.rgb() & 0xffffffU, {local.x(), local.y(), local.z()}};
      parts[i].solid->draw(screen, canvas, look);
    }
  };
  std::vector<std::thread> workers;
  const std::size_t count = std::min(parts.size(), std::clamp<std::size_t>(std::thread::hardware_concurrency() / 2, 1, 8));
  for (std::size_t i = 1; i < count; ++i) workers.emplace_back(work);
  work();
  for (auto& worker : workers) worker.join();
  QImage image(canvas.width, canvas.height, QImage::Format_ARGB32_Premultiplied);
  for (int y = 0; y < canvas.height; ++y) {
    auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
    for (int x = 0; x < canvas.width; ++x) line[x] = static_cast<QRgb>(canvas.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(canvas.width) + static_cast<std::size_t>(x)].load(std::memory_order_relaxed));
  }
  return image;
}

}  // namespace srf_viz::qt
