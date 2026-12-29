#include "stop_button.hpp"

#include <QIcon>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QStyle>

#include <algorithm>

#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

StopButton::StopButton(EStop level, QWidget* parent) : QPushButton(level == EStop::HoldTorque ? "E-PAUSE" : "E-STOP", parent), pause_(level == EStop::HoldTorque) {
  setProperty("stop", pause_ ? "e_pause" : "e_stop");
  setFocusPolicy(Qt::NoFocus);  // Space · Enter 로 잘못 눌리지 않게
  connect(&tick_, &QTimer::timeout, this, [this] {
    if (!isDown()) return tick_.stop(), update();  // 손가락이 벗어났다
    if (++ticks_ * kTickMs >= kHoldMs) {  // counted, not by the clock: a window that hangs for a second must not turn a short press into a reset
      tick_.stop(), held_ = true;
      on_hold(held_cell_);
    }
    update();
  });
  draw_icon();
}

void StopButton::show_cell(const core::EStopModel::Cell& cell) {
  cell_ = cell;
  setEnabled(!cell.ids.empty());
  const bool on = lit(cell);
  setToolTip(on ? QObject::tr("srf-viz.e_stop.hold_to_reset") + ". " + (pause_ ? QString() : QObject::tr("srf-viz.e_stop.torque_comes_back") + ". ") + QObject::tr("srf-viz.e_stop.takes_commands_again") : QString::fromStdString(pause_ ? cell.pause_tooltip : cell.tooltip));
  if (property("on").toBool() == on && icon_enabled_ == isEnabled()) return;
  setProperty("on", on);
  style()->unpolish(this), style()->polish(this);
  draw_icon();
}

void StopButton::mousePressEvent(QMouseEvent* event) {
  QPushButton::mousePressEvent(event);
  held_ = false;
  if (event->button() == Qt::LeftButton && lit(cell_)) held_cell_ = cell_, ticks_ = 0, tick_.start(kTickMs);  // 이 사람이 본 누름을 푼다
}

void StopButton::mouseReleaseEvent(QMouseEvent* event) {
  tick_.stop();
  if (held_) setDown(false);  // 길게 누른 것의 끝은 누름이 아니다
  QPushButton::mouseReleaseEvent(event);
  held_ = false;
  update();
}

void StopButton::paintEvent(QPaintEvent* event) {
  QPushButton::paintEvent(event);
  if (!tick_.isActive()) return;
  QPainter painter(this);
  painter.setRenderHint(QPainter::Antialiasing);
  QPainterPath shape;
  shape.addRoundedRect(rect(), 7, 7);
  painter.setClipPath(shape);
  painter.fillRect(QRectF(0, 0, width() * std::min(1.0, ticks_ * kTickMs / static_cast<double>(kHoldMs)), height()), QColor(255, 255, 255, 97));
}

void StopButton::draw_icon() {
  icon_enabled_ = isEnabled();
  const bool on = property("on").toBool();
  QPixmap image(32, 32);
  image.fill(Qt::transparent);
  QPainter painter(&image);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setPen(Qt::NoPen);
  painter.setBrush(!isEnabled() ? QColor("#667286") : pause_ ? QColor(on ? "#1a1204" : "#e0a030") : QColor(on ? "#ffffff" : "#e5484d"));
  if (pause_) painter.drawRoundedRect(8, 6, 6, 20, 2, 2), painter.drawRoundedRect(18, 6, 6, 20, 2, 2);
  else painter.drawPolygon(QPolygonF({{10.6, 3.6}, {21.4, 3.6}, {28.4, 10.6}, {28.4, 21.4}, {21.4, 28.4}, {10.6, 28.4}, {3.6, 21.4}, {3.6, 10.6}}));
  painter.end();
  setIcon(QIcon(image));
  setIconSize({14, 14});
}

}  // namespace srf_viz::qt
