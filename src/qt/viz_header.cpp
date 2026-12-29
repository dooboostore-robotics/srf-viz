#include "viz_header.hpp"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QSettings>
#include <QStyle>
#include <QToolButton>

#include "srf_viz/qt/status_dot.hpp"
#include "srf_viz/qt/translator.hpp"
#include "target_button.hpp"

namespace srf_viz::qt {

VizHeader::VizHeader(QWidget* parent) : QWidget(parent) {
  setObjectName("vizHeader");
  setAttribute(Qt::WA_StyledBackground);
  setFixedHeight(48);
  auto* line = new QHBoxLayout(this);
  line->setContentsMargins(14, 0, 14, 0);
  line->setSpacing(16);
  left_ = pane_toggle(true);
  right_ = pane_toggle(false);
  auto* brand = new QLabel("srf <span style='color:#54d18c'>qt</span>", this);
  brand->setObjectName("brand");
  auto* status = new QHBoxLayout();
  status->setSpacing(6);
  dot_ = new StatusDot(this);
  connection_ = new QLabel(this);
  connection_->setObjectName("connection");
  status->addWidget(dot_);
  status->addWidget(connection_);
  targets_ = new TargetButton(this);
  targets_->hide();
  connect(targets_, &QToolButton::clicked, this, &VizHeader::open_targets);
  auto* language = new QComboBox(this);  // kept on this computer, --lang wins
  language->setObjectName("language");
  language->setAccessibleName("Language");
  for (const auto& code : i18n::languages()) language->addItem(QString::fromStdString(code).toUpper(), QString::fromStdString(code));
  language->setCurrentIndex(language->findData(QString::fromStdString(i18n::language())));
  connect(language, &QComboBox::activated, this, [language] {
    QSettings("srf", "viz").setValue("language", language->currentData());
    Translator::instance().set_language(language->currentData().toString().toStdString());
  });
  line->addWidget(left_);
  line->addWidget(brand);
  line->addLayout(status);
  line->addStretch(1);
  line->addWidget(targets_);
  line->addWidget(language);
  line->addWidget(right_);
}

QToolButton* VizHeader::pane_toggle(bool left) {
  auto* button = new QToolButton(this);
  button->setObjectName("paneToggle");
  button->setText(left ? "◧" : "◨");
  button->setFixedSize(33, 22);
  say(button, left ? i18n::tr_later("srf-viz.viz_window.fold_the_left_side_ctrl") : i18n::tr_later("srf-viz.viz_window.fold_the_right_side_ctrl"), "toolTip");
  connect(button, &QToolButton::clicked, this, left ? &VizHeader::fold_left : &VizHeader::fold_right);
  return button;
}

void VizHeader::show_folded(bool left, bool right) {
  for (const auto& [button, off] : {std::pair{left_, left}, {right_, right}}) {
    button->setProperty("off", off);
    button->style()->unpolish(button), button->style()->polish(button);
  }
}

void VizHeader::show_connection(bool connected, const QString& endpoint) {
  dot_->set_on(connected);
  connection_->setText(QObject::tr(connected ? "srf-viz.viewer.robot_connected" : "srf-viz.viewer.robot_not_connected"));
  connection_->setToolTip(endpoint);
}

}  // namespace srf_viz::qt
