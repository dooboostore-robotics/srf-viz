#include "tui/plugins/map/map_plugin.hpp"

#include <memory>

#include "tui/plugins/map/displays_section.hpp"
#include "tui/plugins/map/map_page.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/menus/go_menu.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::features {

void MapTuiPlugin::install(tui::App& app) {
  layers_.install(app.map(), app.store(), app.frames());
  app.navigator().route("map", [&app](const core::Params&) { return std::make_unique<MapPage>(app.map()); });
  app.window().main_menu().add<tui::GoMenu>("g", i18n::tr_later("srf-viz.common.map"), app.window(), [&app] { return app.navigator().make("map"); });
  app.window().left().add<DisplaysSection>(0, app.map());
}

}  // namespace srf_viz::features
