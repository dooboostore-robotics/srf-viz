#include "features/map/tui/map_plugin.hpp"

#include <memory>

#include "features/map/tui/displays_section.hpp"
#include "features/map/tui/map_page.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/menus/go_menu.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::features {

void MapTuiPlugin::install(tui::App& app) {
  layers_.install(app.map(), app.store(), app.frames());
  app.navigator().route("map", [&app](const core::Params&) { return std::make_unique<MapPage>(app.map()); });
  app.window().main_menu().add<tui::GoMenu>("g", tr("Map"), app.window(), [&app] { return app.navigator().make("map"); });
  app.window().left().add<DisplaysSection>(2, app.map());
}

}  // namespace srf_viz::features
