#include "srf_viz/qt/tool_line.hpp"

#include <QHBoxLayout>
#include <QScrollBar>
#include <QToolButton>
#include <QWheelEvent>

namespace srf_viz::qt {

constexpr int kHeight = 36;

ToolLine::ToolLine(QWidget* parent) : QScrollArea(parent) {
  setObjectName("view-tools");
  setWidgetResizable(true);
  setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  setFocusPolicy(Qt::NoFocus);  // the keys stay with the view
  auto* inside = new QWidget();
  auto* line = new QHBoxLayout(inside);
  line->setContentsMargins(8, 0, 8, 0);
  line->setSpacing(4);
  line->addStretch(1);
  setWidget(inside);
  fit_height();
}

void ToolLine::add(QAction* action) {
  auto* button = new QToolButton();
  button->setDefaultAction(action);
  button->setToolButtonStyle(Qt::ToolButtonTextOnly);
  button->setFocusPolicy(Qt::NoFocus);
  add(button);
}

void ToolLine::add(QWidget* control) {
  auto* line = static_cast<QHBoxLayout*>(widget()->layout());
  line->insertWidget(line->count() - 1, control);  // before the stretch
  fit_height();
}

void ToolLine::resizeEvent(QResizeEvent* event) {
  QScrollArea::resizeEvent(event);
  fit_height();
}

void ToolLine::wheelEvent(QWheelEvent* event) {
  const QPoint turned = event->angleDelta();
  horizontalScrollBar()->setValue(horizontalScrollBar()->value() - (turned.x() != 0 ? turned.x() : turned.y()));
  event->accept();
}

void ToolLine::fit_height() { setFixedHeight(kHeight + (widget()->minimumSizeHint().width() > width() ? horizontalScrollBar()->sizeHint().height() : 0)); }

}  // namespace srf_viz::qt
