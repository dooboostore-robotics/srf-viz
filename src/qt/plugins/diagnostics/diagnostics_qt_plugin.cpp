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
#include <string>
#include <vector>

#include "srf_viz/core/models/diagnostics/diagnostics_model.hpp"
#include "srf_viz/qt/viz_model.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

namespace {

constexpr const char* kMuted = "#8e9bb0";

QColor level_color(int level) {
  switch (level) {
    case 0:
      return QColor("#3fbf7f");
    case 1:
      return QColor("#e0a030");
    case 2:
      return QColor("#e05252");
    default:
      return QColor(kMuted);
  }
}

QString item_key(const QTreeWidgetItem* item) { return item->data(0, Qt::UserRole).toString(); }

}  // namespace

DiagnosticsPlugin::DiagnosticsPlugin() : VizPlugin({"diagnostics", "Diagnostics", "1.0", {"diagnostics"}}) {}

DiagnosticsPlugin::~DiagnosticsPlugin() { shutdown(); }

void DiagnosticsPlugin::initialize(VizHost& host) {
  if (active_) {
    return;
  }
  auto& store = host.model().store();
  model_ = std::make_unique<core::DiagnosticsModel>(store, store.robots());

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
  model_.reset();
}

void DiagnosticsPlugin::refresh() {
  if (!active_) return;
  using Row = core::DiagnosticsRow;
  const auto groups = model_->groups();
  // As the web says it: "pak#00f7d6: WARN (agg) · pa23#…", without an App "Overall: …"
  QStringList states;
  int worst = -1;
  for (const auto& group : groups) {
    states << QString::fromStdString((group.app.empty() ? i18n::tr("srf-viz.diagnostics.overall") : group.label) + ": " +
                                     (group.toplevel ? Row::level_name(*group.toplevel) : i18n::tr("srf-viz.diagnostics.no_state")) + " (" + group.source + ")");
    worst = std::max(worst, group.toplevel.value_or(-1));
  }
  summary_->setText(groups.empty() ? QObject::tr("srf-viz.diagnostics.no_diagnostics") : states.join(" · "));
  summary_->setStyleSheet(QString("color: %1;").arg(level_color(worst).name()));

  tree_->setUpdatesEnabled(false);
  tree_->clear();
  std::vector<QTreeWidgetItem*> open;  // groups are unfolded, and what a person unfolded stays so
  for (const auto& group : groups) {
    if (!group.app.empty()) {
      auto* head = new QTreeWidgetItem(tree_, {QString::fromStdString(group.label)});
      head->setForeground(0, QBrush(QColor(kMuted)));
      head->setFlags(Qt::ItemIsEnabled);
    }
    QTreeWidgetItem* top = nullptr;
    for (const auto& row : group.rows) {
      auto* item = row.depth > 0 && top != nullptr ? new QTreeWidgetItem(top) : new QTreeWidgetItem(tree_);
      if (row.depth == 0) top = item;
      const QString key = QString::fromStdString(row.key());
      item->setData(0, Qt::UserRole, key);
      if (row.group || expanded_.contains(key)) open.push_back(item);
      item->setText(0, QString::fromStdString(row.name));
      item->setText(1, Row::level_name(row.level));
      item->setText(2, QString::fromStdString(row.message));
      item->setForeground(1, QBrush(level_color(row.level)));
      if (!row.hardware_id.empty()) item->setToolTip(0, QString("hardware_id: %1").arg(QString::fromStdString(row.hardware_id)));
      for (const auto& value : row.values) {
        auto* child = new QTreeWidgetItem(item);
        child->setText(0, QString::fromStdString(value.key));
        child->setText(2, QString::fromStdString(value.value));
        child->setForeground(0, QBrush(QColor(kMuted)));
      }
    }
  }
  for (auto* item : open) item->setExpanded(true);
  tree_->setUpdatesEnabled(true);
}

}  // namespace srf_viz::qt
