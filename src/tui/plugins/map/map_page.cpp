#include "tui/plugins/map/map_page.hpp"

#include "srf_viz/core/map/map_scene.hpp"
#include "srf_viz/tui/menus/action_item.hpp"
#include "srf_viz/tui/menus/toggle_item.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::features {

MapPage::MapPage(core::MapScene& scene) : Page(i18n::tr_later("srf-viz.common.map")) {
  add<tui::ActionItem>("+", i18n::tr_later("srf-viz.map.zoom_in"), [&scene] { scene.on_key(core::Key("+")); });
  add<tui::ActionItem>("-", i18n::tr_later("srf-viz.map.zoom_out"), [&scene] { scene.on_key(core::Key("-")); });
  add<tui::ActionItem>("f", i18n::tr_later("srf-viz.common.fit"), [&scene] { scene.fit(); });
  add<tui::ToggleItem>("", i18n::tr_later("srf-viz.map.follow_the_robot_r"), [&scene] { return scene.following(); }, [&scene](bool on) { scene.set_following(on); });
}

}  // namespace srf_viz::features
