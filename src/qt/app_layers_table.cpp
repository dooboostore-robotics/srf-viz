#include "app_layers_table.hpp"

#include <QAction>
#include <QCheckBox>
#include <QGridLayout>
#include <QLabel>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

#include "srf_viz/core/i18n.hpp"
#include "srf_viz/qt/scene_view.hpp"
#include "srf_viz/qt/status_dot.hpp"
#include "srf_viz/qt/translator.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt {

AppLayersTable::AppLayersTable(VizModel& model, AppOverlays& overlays, const SceneView& scene, QWidget* parent) : QFrame(parent), model_(model), overlays_(overlays), scene_(scene) {
  setObjectName("appLayers");
  setCursor(Qt::ArrowCursor);
  auto* lines = new QVBoxLayout(this);
  lines->setContentsMargins(8, 6, 8, 6);
  lines->setSpacing(4);
  auto* title = say(new QLabel(this), "srf-viz.viewer.apps_what_to_draw_reference");
  title->setObjectName("appLayersTitle");
  lines->addWidget(title);
  hide();
  on_language(this, [this] { shown_.clear(), refresh(); });
}

std::vector<AppLayersTable::Column> AppLayersTable::columns() const {
  static constexpr struct { AppOverlays::Layer layer; const char* label; const char* key; } kAll[] = {  // key: the switch in the tool line. null = a plugin says that it is there
      {AppOverlays::kTf, "TF", "axes"},
      {AppOverlays::kScan, i18n::tr_later("srf-viz.common.scan"), "scan"},
      {AppOverlays::kPoints, i18n::tr_later("srf-viz.viewer.points"), nullptr},
      {AppOverlays::kBody, i18n::tr_later("srf-viz.viewer.model"), "model"},
      {AppOverlays::kPlan, i18n::tr_later("srf-viz.common.plan"), nullptr},
      {AppOverlays::kLocalPlan, i18n::tr_later("srf-viz.common.local_plan"), nullptr},
      {AppOverlays::kTrail, i18n::tr_later("srf-viz.common.trail"), nullptr},
      {AppOverlays::kMarkers, i18n::tr_later("srf-viz.viewer.markers"), nullptr},
  };
  std::vector<Column> out;
  for (const auto& [layer, label, key] : kAll) {
    auto* display = key == nullptr ? nullptr : scene_.findChild<QAction*>(QString("displays/") + key);
    if (display != nullptr || overlays_.has_column(layer)) out.push_back({layer, label, display});
  }
  return out;
}

void AppLayersTable::refresh() {
  std::vector<std::string> apps;
  for (const auto& group : model_.app_topic_rows())
    if (!group.app.empty()) apps.push_back(group.app);
  const auto now = columns();
  std::string shown = model_.focus_robot();
  for (const auto& column : now) shown += std::string("|") + column.label + (column.display == nullptr || column.display->isChecked() ? "1" : "0");
  const auto seen = model_.robot_rows();
  for (const auto& app : apps) {
    shown += "\n" + model_.app_label(app) + (std::any_of(seen.begin(), seen.end(), [&](const auto& one) { return one.name == app && one.online; }) ? "+" : "-") + (overlays_.chosen(app, AppOverlays::kShown) ? "1" : "0");
    for (const auto& column : now) shown += overlays_.chosen(app, column.layer) ? "1" : "0";
    const auto note = overlays_.note(app);
    shown += (note.text + "|" + note.tone).toStdString();
  }
  if (shown == shown_) return;
  shown_ = shown;
  setVisible(!apps.empty());
  build(apps, now);
}

QCheckBox* AppLayersTable::check(bool on, const QString& about, const std::vector<std::string>& apps, const Column& column) {
  auto* box = new QCheckBox(grid_);
  box->setChecked(on);
  box->setToolTip(about);
  connect(box, &QCheckBox::toggled, this, [this, apps, column](bool now) {
    if (now && column.display != nullptr) column.display->setChecked(true);  // off in the tool line above: that too
    for (const auto& app : apps) overlays_.choose(app, column.layer, now);
    QTimer::singleShot(0, this, &AppLayersTable::refresh);  // not here: it deletes this box
  });
  return box;
}

void AppLayersTable::build(const std::vector<std::string>& apps, const std::vector<Column>& columns) {
  delete grid_;
  grid_ = new QWidget(this);
  auto* cells = new QGridLayout(grid_);
  cells->setContentsMargins(0, 0, 0, 0);
  cells->setHorizontalSpacing(10);
  cells->setVerticalSpacing(5);
  const auto word = [&](const char* key, int row, int column) {
    auto* label = new QLabel(QObject::tr(key), grid_);
    label->setObjectName("appLayersHead");
    cells->addWidget(label, row, column, Qt::AlignCenter);
  };
  const Column whole{AppOverlays::kShown, i18n::tr_later("srf-viz.viewer.all"), nullptr};
  std::vector<Column> all{whole};
  all.insert(all.end(), columns.begin(), columns.end());
  word("srf-viz.common.robot", 0, 1);
  word("srf-viz.viewer.all", 1, 1);
  const std::string reference = model_.focus_robot();
  const auto seen = model_.robot_rows();
  for (std::size_t c = 0; c < all.size(); ++c) {
    const Column& column = all[c];
    const int at = c == 0 ? 0 : static_cast<int>(c) + 1;  // the name stands second
    const bool off = column.display != nullptr && !column.display->isChecked();
    word(column.label, 0, at);
    const auto chosen = [&](const std::string& app) { return !off && overlays_.chosen(app, column.layer); };
    cells->addWidget(check(std::all_of(apps.begin(), apps.end(), chosen), c == 0 ? QObject::tr("srf-viz.viewer.show_or_hide_all_apps") : QObject::tr("srf-viz.viewer.show_or_hide_for_all").replace("%s", QObject::tr(column.label)), apps, column), 1, at, Qt::AlignCenter);
    for (std::size_t r = 0; r < apps.size(); ++r) {
      const QString about = off ? QObject::tr("srf-viz.viewer.off_in_the_tool_bar").replace("%s", QObject::tr(column.label)) : c == 0 ? QObject::tr("srf-viz.viewer.show_or_hide_this_robot") : QString::fromStdString(model_.app_label(apps[r])) + ": " + QObject::tr(column.label);
      auto* box = check(chosen(apps[r]), about, {apps[r]}, column);
      box->setObjectName(QString("%1/%2").arg(QString::fromStdString(apps[r])).arg(static_cast<unsigned>(column.layer)));
      cells->addWidget(box, static_cast<int>(r) + 3, at, Qt::AlignCenter);
    }
  }
  auto* rule = new QFrame(grid_);
  rule->setObjectName("topicLegendLine");
  rule->setFixedHeight(1);
  cells->addWidget(rule, 2, 0, 1, static_cast<int>(all.size()) + 1);
  for (std::size_t r = 0; r < apps.size(); ++r) {
    const bool mine = apps[r] == reference;
    auto* who = new QWidget(grid_);
    auto* line = new QHBoxLayout(who);
    line->setContentsMargins(0, 0, 0, 0);
    line->setSpacing(5);
    auto* dot = new StatusDot(who);
    dot->set_on(std::any_of(seen.begin(), seen.end(), [&](const auto& one) { return one.name == apps[r] && one.online; }));
    auto* name = new QLabel((mine ? "★ " : "") + QString::fromStdString(model_.app_label(apps[r])), who);
    name->setObjectName(mine ? "appLayersReference" : "appLayersName");
    line->addWidget(dot);
    line->addWidget(name, 1);
    if (const auto note = overlays_.note(apps[r]); !note.text.isEmpty()) {
      auto* below = new QLabel(grid_);
      below->setObjectName("appLayersNote");
      below->setProperty("tone", note.tone);
      below->ensurePolished();
      below->setText(below->fontMetrics().elidedText(note.text, Qt::ElideRight, 130));
      below->setToolTip(note.text);
      auto* both = new QWidget(grid_);
      auto* lines = new QVBoxLayout(both);
      lines->setContentsMargins(0, 0, 0, 0);
      lines->setSpacing(1);
      lines->addWidget(who);
      lines->addWidget(below);
      who = both;
    }
    cells->addWidget(who, static_cast<int>(r) + 3, 1);
  }
  layout()->addWidget(grid_);
  grid_->show();
  adjustSize();
}

}  // namespace srf_viz::qt
