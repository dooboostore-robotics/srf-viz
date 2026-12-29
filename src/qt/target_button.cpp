#include "target_button.hpp"

#include <QHBoxLayout>
#include <QLabel>

#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

TargetButton::TargetButton(QWidget* parent) : QToolButton(parent) {
  setObjectName("targetButton");
  say(this, "srf-viz.viz_window.choose_the_targets_robots_that", "toolTip");
  auto* line = new QHBoxLayout(this);
  line->setContentsMargins(11, 5, 11, 5);
  line->setSpacing(6);
  text_ = new QLabel(this);
  text_->setObjectName("targetText");
  for (auto* part : {say(new QLabel(this), "srf-viz.common.targets"), text_, new QLabel("▾", this)}) {
    part->setAttribute(Qt::WA_TransparentForMouseEvents);
    line->addWidget(part);
  }
}

void TargetButton::show_targets(const QString& text) {
  if (text_->text() == text) return;
  text_->setText(text);
  setAccessibleName(text);
  updateGeometry();
}

QSize TargetButton::sizeHint() const { return layout()->sizeHint(); }

}  // namespace srf_viz::qt
