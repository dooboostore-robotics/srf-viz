#include "window/follow_switch.hpp"

#include <QCheckBox>

#include "srf_viz/qt/map_view.hpp"
#include "srf_viz/qt/scene_view.hpp"
#include "srf_viz/qt/tool_line.hpp"
#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

FollowSwitch::FollowSwitch(SceneView& scene, MapView2D& map, const std::vector<ToolLine*>& lines) : QObject(&scene), scene_(scene), map_(map) {
  for (auto* line : lines) {
    auto* box = boxes_.emplace_back(say(new QCheckBox(line), "srf-viz.common.follow_f"));
    box->setObjectName("follow");
    box->setFocusPolicy(Qt::NoFocus);  // the keys stay with the view
    say(box, "srf-viz.viz_window.follow_the_reference_robot_f", "toolTip");
    connect(box, &QCheckBox::toggled, this, &FollowSwitch::show);
    line->add(box);
  }
  connect(&scene, &SceneView::follow_changed, this, &FollowSwitch::show);
  connect(&map, &MapView2D::follow_changed, this, &FollowSwitch::show);
  show(scene.follow());
}

void FollowSwitch::show(bool follow) {
  for (auto* box : boxes_) box->setChecked(follow);
  if (scene_.follow() != follow) scene_.set_follow(follow);
  map_.set_follow(follow);
}

}  // namespace srf_viz::qt
