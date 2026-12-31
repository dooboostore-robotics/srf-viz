#include "window/control_panel.hpp"

#include <QButtonGroup>
#include <QDockWidget>
#include <QScrollArea>
#include <QScrollBar>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

#include "flow_layout.hpp"
#include "srf_viz/qt/panel_box.hpp"
#include "srf_viz/qt/translator.hpp"
#include "srf_viz/qt/viz_model.hpp"
#include "window/panel_route.hpp"

namespace srf_viz::qt {

ControlPanel::ControlPanel(QWidget* parent) : QWidget(parent) {
  setMinimumWidth(240);
  setMaximumWidth(760);
  setAttribute(Qt::WA_StyledBackground);  // a class of its own paints no background of the style sheet without it
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  line_ = new QWidget(this);
  line_->setObjectName("panelTabs");
  new FlowLayout(line_);
  layout->addWidget(line_);
  panels_ = new QTabWidget(this);
  panels_->setObjectName("control-panel");
  panels_->setDocumentMode(true);
  panels_->tabBar()->hide();
  layout->addWidget(panels_, 1);
  buttons_ = new QButtonGroup(line_);
  buttons_->setExclusive(true);
  connect(panels_, &QTabWidget::currentChanged, this, [this](int index) {
    if (auto* button = buttons_->button(index); button != nullptr) button->setChecked(true);
  });
}

void ControlPanel::add_panel(const QDockWidget& dock) {
  auto* page = new QWidget();
  auto* column = new QVBoxLayout(page);
  column->setContentsMargins(8, 8, 8, 8);
  auto* box = new PanelBox(dock.windowTitle(), page);
  column->addWidget(box, 1);
  column->addStretch(0);
  box->body()->addWidget(routes_.emplace_back(new PanelRoute(dock, box)));
  box->body()->addWidget(dock.widget(), 1);
  auto* scroll = new QScrollArea(panels_);
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);
  scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  scroll->setWidget(page);
  const int index = panels_->addTab(scroll, QString());  // 탭 줄은 숨었다: 이름은 아래 단추에
  // 패널이 잘리지 않게 오른쪽 폭을 가장 넓은 패널 내용에 맞춘다 (웹은 줄바꿈 — Qt 레이아웃은 최소 폭이 있다)
  setMinimumWidth(std::max(minimumWidth(), std::min(560, page->minimumSizeHint().width() + scroll->verticalScrollBar()->sizeHint().width() + 4)));
  auto* button = new QToolButton(line_);
  button->setObjectName("panelTab");
  say(button, dock.property("srfTab").isValid() ? dock.property("srfTab").toString() : dock.windowTitle());
  button->setCheckable(true);
  button->setFocusPolicy(Qt::NoFocus);
  line_->layout()->addWidget(button);
  buttons_->addButton(button, index);
  connect(button, &QToolButton::clicked, this, [this, index] { panels_->setCurrentIndex(index); });
  panels_->setCurrentIndex(index);
  button->setChecked(true);
}

void ControlPanel::show_first() { panels_->setCurrentIndex(0); }

void ControlPanel::show_routes(const VizModel& model) {
  const QString text = QString::fromStdString(model.targets_text());
  const auto targets = model.targets();
  const auto reference = model.focus_robot();
  QString all = text;
  if (targets.size() > 1) {
    QStringList labels;
    for (const auto& name : targets) labels << QString::fromStdString((name == reference ? "★ " : "") + model.app_label(name));
    all = labels.join(", ") + " " + QObject::tr("srf-viz.common.all_targets");
  }
  const bool any = !model.robot_rows().empty();
  for (auto* route : routes_) route->show_apps(text, all, any);
}

}  // namespace srf_viz::qt
