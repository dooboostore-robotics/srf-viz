#include "srf_viz/qt/status_dot.hpp"

#include <QPainter>

namespace srf_viz::qt {

StatusDot::StatusDot(QWidget* parent) : QWidget(parent) { setFixedSize(8, 8); }

void StatusDot::set_on(bool on) {
  if (on_ == on) return;
  on_ = on;
  update();
}

void StatusDot::paintEvent(QPaintEvent*) {
  QPainter painter(this);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setPen(Qt::NoPen);
  painter.setBrush(QColor(on_ ? "#54d18c" : "#ff6b6b"));
  painter.drawEllipse(rect());
}

}  // namespace srf_viz::qt
