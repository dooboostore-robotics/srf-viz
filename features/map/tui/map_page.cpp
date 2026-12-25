#include "features/map/tui/map_page.hpp"

#include "srf_viz/core/map/map_scene.hpp"
#include "srf_viz/tui/menus/action_item.hpp"
#include "srf_viz/tui/menus/toggle_item.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::features {

MapPage::MapPage(core::MapScene& scene) : Page(tr("Map")) {
  add<tui::ActionItem>("+", tr("Zoom in"), [&scene] { scene.on_key(core::Key("+")); });
  add<tui::ActionItem>("-", tr("Zoom out"), [&scene] { scene.on_key(core::Key("-")); });
  add<tui::ActionItem>("f", tr("Fit"), [&scene] { scene.fit(); });
  add<tui::ToggleItem>("", tr("Follow the robot (r)"), [&scene] { return scene.following(); }, [&scene](bool on) { scene.set_following(on); });
}

}  // namespace srf_viz::features
