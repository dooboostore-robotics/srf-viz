#include "app_topics/app_topics_panel.hpp"

#include <QSettings>
#include <QVBoxLayout>

#include <algorithm>

#include "app_topics/app_topics_box.hpp"
#include "srf_viz/qt/app_overlays.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt {

AppTopicsPanel::AppTopicsPanel(VizModel& model, AppOverlays& overlays, QWidget* parent) : PanelBox("srf-viz.common.app_topics", parent), model_(model), overlays_(overlays) {
  body()->setSpacing(6);
  body()->setContentsMargins(0, 0, 0, 6);
  for (const auto& topic : QSettings("srf", "viz").value("topics_off").toStringList()) off_.insert(topic);
}

AppTopicsBox* AppTopicsPanel::add_box(const std::string& app) {
  auto* box = new AppTopicsBox(app, this);
  connect(box, &AppTopicsBox::opened, this, &AppTopicsPanel::opened);
  connect(box, &AppTopicsBox::draw, this, [this, app](bool on) { overlays_.choose(app, AppOverlays::kShown, on); });
  connect(box, &AppTopicsBox::subscribe, this, [this](const QString& topic, bool on) {
    model_.set_topic_subscribed(topic.toStdString(), on);
    remember_off(topic, !on);
    refresh();
  });
  return box;
}

void AppTopicsPanel::refresh() {
  (void)model_.remote_topics();  // asks the attached Apps again every 2 s
  auto groups = model_.app_topic_rows();
  const auto apps = model_.robot_rows();
  for (std::size_t i = boxes_.size(); i-- > 0;) {
    if (std::any_of(groups.begin(), groups.end(), [&](const auto& group) { return group.app == boxes_[i]->app(); })) continue;
    boxes_[i]->hide();
    boxes_[i]->deleteLater();
    boxes_.erase(boxes_.begin() + static_cast<std::ptrdiff_t>(i));
  }
  for (std::size_t i = 0; i < groups.size(); ++i) {
    auto& [app, rows] = groups[i];
    const auto found = std::find_if(boxes_.begin(), boxes_.end(), [&app = app](const auto* box) { return box->app() == app; });
    AppTopicsBox* box = found == boxes_.end() ? add_box(app) : *found;
    if (found == boxes_.end() || static_cast<std::size_t>(found - boxes_.begin()) != i) {
      if (found != boxes_.end()) boxes_.erase(found);
      boxes_.insert(boxes_.begin() + static_cast<std::ptrdiff_t>(i), box);
      body()->insertWidget(static_cast<int>(i), box);
    }
    for (auto& row : rows)  // switched off by the person: also when a plugin subscribes to it again
      if (row.subscribed && off_.contains(QString::fromStdString(row.topic))) model_.set_topic_subscribed(row.topic, false), row.subscribed = false;
    const auto seen = std::find_if(apps.begin(), apps.end(), [&app = app](const auto& one) { return one.name == app; });
    box->show_app(QString::fromStdString(model_.app_label(app)), seen != apps.end() && seen->online, overlays_.chosen(app, AppOverlays::kShown));
    box->show_rows(rows);
  }
}

void AppTopicsPanel::remember_off(const QString& topic, bool off) {
  if (off) off_.insert(topic);
  else off_.remove(topic);
  QStringList list(off_.begin(), off_.end());
  list.sort();
  QSettings("srf", "viz").setValue("topics_off", list);
}

}  // namespace srf_viz::qt
