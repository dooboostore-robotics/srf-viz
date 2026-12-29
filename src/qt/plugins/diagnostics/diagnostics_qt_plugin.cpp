#include "diagnostics_qt_plugin.hpp"

#include <QBrush>
#include <QColor>
#include <QDockWidget>
#include <QHeaderView>
#include <QLabel>
#include <QStringList>
#include <QMainWindow>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "diagnostics_view.hpp"
#include "srf_viz/qt/viz_model.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

namespace {

QColor level_color(int level) {
  switch (level) {
    case 0:
      return QColor("#3fbf7f");
    case 1:
      return QColor("#e0a030");
    case 2:
      return QColor("#e05252");
    default:
      return QColor("#8e9bb0");
  }
}

// 펼침 상태를 기억하는 열쇠: 그룹 안이면 "그룹/이름"
QString item_key(const QTreeWidgetItem* item) {
  return item->parent() != nullptr ? item->parent()->text(0) + "/" + item->text(0) : item->text(0);
}

}  // namespace

DiagnosticsPlugin::DiagnosticsPlugin() : VizPlugin({"diagnostics", "Diagnostics", "1.0", {"diagnostics"}}) {}

DiagnosticsPlugin::~DiagnosticsPlugin() { shutdown(); }

void DiagnosticsPlugin::initialize(VizHost& host) {
  if (active_) {
    return;
  }
  view_ = std::make_unique<DiagnosticsView>(host.model().node());
  host_ = &host;

  dock_ = new QDockWidget(i18n::english("srf-viz.common.diagnostics"), &host.window());
  dock_->setObjectName("diagnosticsDock");
  dock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea | Qt::BottomDockWidgetArea);
  dock_->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable |
                     QDockWidget::DockWidgetClosable);
  auto* panel = new QWidget(dock_);
  auto* layout = new QVBoxLayout(panel);
  layout->setContentsMargins(8, 8, 8, 8);
  layout->setSpacing(6);
  summary_ = say(new QLabel(panel), "srf-viz.diagnostics.no_diagnostics");
  tree_ = new QTreeWidget(panel);
  tree_->setColumnCount(3);
  on_language(tree_, [this] { tree_->setHeaderLabels({QObject::tr("srf-viz.diagnostics.name"), QObject::tr("srf-viz.diagnostics.state"), QObject::tr("srf-viz.diagnostics.message")}); });
  tree_->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
  tree_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  tree_->setUniformRowHeights(true);
  connect(tree_, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem* item) { expanded_.insert(item_key(item)); });
  connect(tree_, &QTreeWidget::itemCollapsed, this, [this](QTreeWidgetItem* item) { expanded_.remove(item_key(item)); });
  layout->addWidget(summary_);
  layout->addWidget(tree_, 1);
  dock_->setWidget(panel);
  host.add_dock(dock_, Qt::RightDockWidgetArea);

  timer_ = new QTimer(this);
  connect(timer_, &QTimer::timeout, this, &DiagnosticsPlugin::refresh);
  timer_->start(1000);
  active_ = true;
  refresh();
}

void DiagnosticsPlugin::shutdown() {
  if (!active_) {
    return;
  }
  active_ = false;
  if (timer_ != nullptr) {
    timer_->stop();
  }
  view_.reset();
}

namespace {

// 로봇 여럿: "[이름] " 이 붙은 항목을 로봇별 가장 나쁜 상태로 (웹 요약 줄의 origin 별 상태). 이름 없는 항목은 "이 App"
QString per_app_summary(const std::vector<DiagnosticsRow>& rows) {
  std::map<std::string, int> worst;
  for (const auto& row : rows) {
    std::string app = i18n::tr("srf-viz.common.this_app");
    if (row.name.rfind('[', 0) == 0) {
      if (const auto end = row.name.find("] "); end != std::string::npos) app = row.name.substr(1, end - 1);
    }
    auto [it, inserted] = worst.emplace(app, row.level);
    if (!inserted) it->second = std::max(it->second, static_cast<int>(row.level));
  }
  if (worst.size() < 2 && (worst.empty() || worst.begin()->first == i18n::tr("srf-viz.common.this_app"))) return {};
  QStringList parts;
  for (const auto& [app, level] : worst) {
    parts << QString("%1: <span style='color:%2'>%3</span>")
                 .arg(QString::fromStdString(app), level_color(level).name(), diagnostic_level_name(level));
  }
  return parts.join(" · ");
}

}  // namespace

void DiagnosticsPlugin::refresh() {
  if (!active_ || view_ == nullptr) {
    return;
  }
  const DiagnosticsSnapshot snapshot = view_->snapshot(host_->model().targets());
  const QString source = snapshot.aggregated ? QString("diagnostics_agg") : "diagnostics (" + QObject::tr("srf-viz.common.collected_here") + ")";
  if (snapshot.toplevel) {
    summary_->setText((QObject::tr("srf-viz.diagnostics.overall") + ": <b>%1</b> · %2")
                          .arg(diagnostic_level_name(snapshot.toplevel->level), source));
    summary_->setStyleSheet(QString("color: %1;").arg(level_color(snapshot.toplevel->level).name()));
  } else {
    summary_->setText((QObject::tr("srf-viz.diagnostics.no_overall_state_no_diagnostic") + " · %1").arg(source));
    summary_->setStyleSheet("color: #8e9bb0;");
  }
  if (const QString apps = per_app_summary(snapshot.rows); !apps.isEmpty()) {
    summary_->setText(summary_->text() + "<br>" + apps);
  }

  tree_->setUpdatesEnabled(false);
  tree_->clear();
  QTreeWidgetItem* group = nullptr;
  // 로봇 여럿: 다른 패널처럼 창 아래 "보는 로봇" 의 것만 ("[이름] " 이 붙은 항목). 보는 로봇이 없으면 모두
  const std::string focus = host_ != nullptr ? host_->model().focus_robot() : std::string();
  const std::string focus_prefix = "[" + focus + "] ";
  for (const auto& row : snapshot.rows) {
    if (!focus.empty() && row.name.rfind('[', 0) == 0 && row.name.rfind(focus_prefix, 0) != 0) continue;
    QTreeWidgetItem* item = nullptr;
    if (row.depth > 0 && group != nullptr) {
      item = new QTreeWidgetItem(group);
    } else {
      item = new QTreeWidgetItem(tree_);
      group = item;
    }
    item->setText(0, QString::fromStdString(row.name));
    item->setText(1, diagnostic_level_name(row.level));
    item->setText(2, QString::fromStdString(row.message));
    item->setForeground(1, QBrush(level_color(row.level)));
    if (!row.hardware_id.empty()) {
      item->setToolTip(0, QString("hardware_id: %1").arg(QString::fromStdString(row.hardware_id)));
    }
    for (const auto& value : row.values) {
      auto* child = new QTreeWidgetItem(item);
      child->setText(0, QString::fromStdString(value.key));
      child->setText(2, QString::fromStdString(value.value));
      child->setForeground(0, QBrush(QColor("#8e9bb0")));
    }
  }
  // 그룹은 기본으로 펼치고, 사용자가 펼친 항목은 다시 펼친다
  for (int i = 0; i < tree_->topLevelItemCount(); ++i) {
    QTreeWidgetItem* top = tree_->topLevelItem(i);
    if (snapshot.aggregated || expanded_.contains(item_key(top))) top->setExpanded(true);
    for (int j = 0; j < top->childCount(); ++j) {
      if (expanded_.contains(item_key(top->child(j)))) top->child(j)->setExpanded(true);
    }
  }
  tree_->setUpdatesEnabled(true);
}

}  // namespace srf_viz::qt
