#include "srf_viz/qt/attitude_view.hpp"
#include "srf_viz/qt/translator.hpp"

#include <QPainter>

#include <cmath>
#include <numbers>
#include <utility>

#include "srf_viz/core/time_chart.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::qt {

namespace {

using Vec = std::array<double, 3>;
constexpr std::array<std::pair<const char*, const char*>, 3> kEnds{{{"left", "x right"}, {"bottom", "y top"}, {nullptr, "z"}}};  // 축의 - · + 끝에 적는 글. front · back 은 면에 적는다
constexpr double kAside = -0.55, kAbove = 0.4;  // 보는 쪽: 옆으로 · 위에서 (rad)

double dot(const Vec& a, const Vec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Vec times(const Vec& a, double k) { return {a[0] * k, a[1] * k, a[2] * k}; }

// 회전의 세 열 (장치 축을 바깥에서 본 방향)
std::array<Vec, 3> axes_of(const srf_engine::msgs::Quaternion& q) {
  const auto [x, y, z, w] = std::array{q.x, q.y, q.z, q.w};
  return {{{1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w)},
           {2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)},
           {2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)}}};
}

}  // namespace

AttitudeView::AttitudeView(std::array<double, 3> box, QWidget* parent) : QWidget(parent), box_(box) { say(this, "srf-viz.attitude.attitude_of_the_device", "accessibleName"); }

void AttitudeView::set(std::optional<srf_engine::msgs::Quaternion> orientation) {
  if (!orientation && !orientation_) return;
  orientation_ = orientation;
  update();
}

void AttitudeView::paintEvent(QPaintEvent*) {
  const Vec right{std::cos(kAside), std::sin(kAside), 0.0};
  const Vec up{-std::sin(kAside) * std::sin(kAbove), std::cos(kAside) * std::sin(kAbove), std::cos(kAbove)};
  const Vec back{std::sin(kAside) * std::cos(kAbove), -std::cos(kAside) * std::cos(kAbove), std::sin(kAbove)};  // 장면 → 눈
  const double scale = std::min(width(), height()) * 0.36;
  const auto at = [&](const Vec& p) { return QPointF(width() / 2.0 + dot(p, right) * scale, height() / 2.0 - dot(p, up) * scale); };

  QPainter painter(this);
  painter.fillRect(rect(), QColor("#0b0f15"));
  painter.setRenderHint(QPainter::Antialiasing);
  QFont font = painter.font();
  font.setPixelSize(12);
  font.setWeight(QFont::DemiBold);
  painter.setFont(font);
  painter.setPen(QPen(QColor("#263041"), 1));
  QPolygonF floor;
  for (int i = 0; i < 48; ++i) floor << at({std::cos(i * std::numbers::pi / 24), std::sin(i * std::numbers::pi / 24), -0.75});
  painter.drawPolygon(floor);
  if (!orientation_) {
    painter.setPen(QColor("#667286"));
    painter.drawText(rect(), Qt::AlignCenter, QObject::tr("srf-viz.attitude.no_orientation"));
    return;
  }

  const auto axes = axes_of(*orientation_);
  const auto write = [&](const Vec& p, const char* text, const QColor& color) {
    painter.setPen(color);
    const QPointF label = at(p);
    painter.drawText(QRectF(label.x() - 30, label.y() - 10, 60, 20), Qt::AlignCenter, text);
  };
  const auto draw_other = [&](std::size_t i) {  // - 쪽 끝의 글
    if (kEnds[i].first != nullptr) write(times(axes[i], -box_[i] / 2 - 0.2), kEnds[i].first, QColor("#8e9bb0"));
  };
  const auto draw_axis = [&](std::size_t i) {
    const auto line = core::axis_lines()[i];
    const double half = box_[i] / 2;
    painter.setPen(QPen(QColor::fromRgb(line.color), 3, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(at(times(axes[i], half)), at(times(axes[i], half + 0.4)));
    write(times(axes[i], half + 0.66), kEnds[i].second, QColor("#cdd6e4"));
  };
  for (std::size_t i = 0; i < 3; ++i) dot(axes[i], back) < 0.0 ? draw_axis(i) : draw_other(i);  // 상자 뒤에 있는 끝부터
  for (std::size_t i = 0; i < 3; ++i) {
    for (const double side : {-1.0, 1.0}) {
      if (dot(axes[i], back) * side <= 0.0) continue;  // 눈에 보이는 면만 (볼록해서 순서가 없다)
      QPolygonF face;
      for (const auto& [u, v] : {std::pair{-1.0, -1.0}, {1.0, -1.0}, {1.0, 1.0}, {-1.0, 1.0}}) {
        Vec corner{};
        corner[i] = side;
        corner[(i + 1) % 3] = u;
        corner[(i + 2) % 3] = v;
        Vec p{};
        for (std::size_t k = 0; k < 3; ++k)
          for (std::size_t axis = 0; axis < 3; ++axis) p[k] += axes[axis][k] * corner[axis] * box_[axis] / 2;
        face << at(p);
      }
      painter.setPen(QPen(QColor("#8e9bb0"), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
      painter.setBrush(i == 2 && side > 0.0 ? QColor("#2c4a6e") : QColor("#1a2230"));
      painter.drawPolygon(face);
      if (i != 2) continue;
      const Vec sideways = times(axes[0], side);  // 뒷면은 뒤에서 보므로 좌우가 바뀐다
      const Vec middle = times(axes[2], side * box_[2] / 2), low = times(axes[1], -box_[1] / 4);
      const QPointF place = at({middle[0] + low[0], middle[1] + low[1], middle[2] + low[2]});
      painter.save();
      painter.setTransform(QTransform(dot(sideways, right), -dot(sideways, up), -dot(axes[1], right), dot(axes[1], up), place.x(), place.y()), true);  // 글을 면 위에 눕힌다
      painter.setPen(QColor("#cdd6e4"));
      painter.drawText(QRectF(-30, -10, 60, 20), Qt::AlignCenter, side > 0.0 ? "front" : "back");
      painter.restore();
    }
  }
  for (std::size_t i = 0; i < 3; ++i) dot(axes[i], back) >= 0.0 ? draw_axis(i) : draw_other(i);
}

}  // namespace srf_viz::qt
