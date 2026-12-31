#include "window/side_panes.hpp"

#include <QAction>
#include <QSettings>
#include <QShowEvent>

#include <algorithm>

namespace srf_viz::qt {

SidePanes::SidePanes(QWidget* parent) : QSplitter(Qt::Horizontal, parent) {
  setChildrenCollapsible(false);
  setHandleWidth(4);
  const QSettings settings("srf", "viz");
  for (auto* side : {&left_, &right_}) side->folded = settings.value(side->kept, false).toBool();
  const auto keys = [this](const char* key, const char* old, void (SidePanes::*fold)()) {
    auto* action = new QAction(this);
    action->setShortcuts({QKeySequence(key), QKeySequence(old)});  // 글 칸에서는 글자로 들어간다
    connect(action, &QAction::triggered, this, fold);
    window()->addAction(action);
  };
  keys("[", "Ctrl+[", &SidePanes::fold_left);
  keys("]", "Ctrl+]", &SidePanes::fold_right);
}

void SidePanes::arrange(QWidget* left, QWidget* views, QWidget* right) {
  left_.pane = left, right_.pane = right;
  right_.filled = false;
  for (auto* pane : {left, views, right}) addWidget(pane);
  setStretchFactor(0, 0);
  setStretchFactor(1, 1);
  setStretchFactor(2, 0);
  left->setVisible(!left_.folded);
  right->hide();
}

void SidePanes::fill_right() {
  right_.filled = true;
  right_.pane->setVisible(!right_.folded);
}

void SidePanes::fold_left() { fold(left_); }
void SidePanes::fold_right() { fold(right_); }

void SidePanes::fold(Side& side) {
  side.folded = !side.folded;
  QSettings("srf", "viz").setValue(side.kept, side.folded);
  side.pane->setVisible(side.filled && !side.folded);
  emit folded(left_.folded, right_.folded);
}

void SidePanes::showEvent(QShowEvent* event) {
  QSplitter::showEvent(event);
  if (event->spontaneous()) return;
  const int width = window()->width(), left = std::clamp(width * 16 / 100, 190, 260), right = std::clamp(width * 24 / 100, 280, 360);  // web --left-width · --right-width
  setSizes({left, width - left - right, right});
}

}  // namespace srf_viz::qt
