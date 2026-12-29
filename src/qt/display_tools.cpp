#include "srf_viz/qt/display_tools.hpp"

#include <QAction>
#include <QSettings>

#include <stdexcept>
#include <utility>

#include "srf_viz/core/i18n.hpp"
#include "srf_viz/qt/map_view.hpp"
#include "srf_viz/qt/scene_view.hpp"
#include "srf_viz/qt/tool_line.hpp"
#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {
namespace {

constexpr std::pair<const char*, const char*> kLabels[] = {
    {"grid", i18n::tr_later("srf-viz.common.grid")},
    {"model", i18n::tr_later("srf-viz.scene.visual")},
    {"collision", i18n::tr_later("srf-viz.scene.collision")},
    {"axes", i18n::tr_later("srf-viz.scene.axes")},
    {"joint_axes", i18n::tr_later("srf-viz.scene.joint_axes")},
    {"scan", i18n::tr_later("srf-viz.common.scan")},
    {"global_costmap", i18n::tr_later("srf-viz.viz_window.global_costmap")},
    {"local_costmap", i18n::tr_later("srf-viz.viz_window.local_costmap")},
};

const char* label_of(const std::string& key) {
  for (const auto& [name, label] : kLabels)
    if (key == name) return label;
  throw std::invalid_argument("no such display: " + key);
}

}  // namespace

DisplayTools::DisplayTools(SceneView& scene, MapView2D& map, std::vector<ToolLine*> lines) : scene_(scene), map_(map), lines_(std::move(lines)) {}

void DisplayTools::add(const std::string& key, const QString& label) {
  const QString kept = "displays/" + QString::fromStdString(key);
  if (scene_.findChild<QAction*>(kept) != nullptr) return;
  auto* action = say(new QAction(&scene_), label.isEmpty() ? QString(label_of(key)) : label);
  action->setObjectName(kept);
  action->setCheckable(true);
  const auto show = [&scene = scene_, &map = map_, key](bool on) {
    scene.set_enabled(key, on);
    map.set_enabled(key, on);
  };
  action->setChecked(QSettings("srf", "viz").value(kept, !label.isEmpty() || scene_.enabled(key)).toBool());
  show(action->isChecked());
  QObject::connect(action, &QAction::toggled, &scene_, [show, kept](bool on) {
    QSettings("srf", "viz").setValue(kept, on);
    show(on);
  });
  for (auto* line : lines_) line->add(action);
}

}  // namespace srf_viz::qt
