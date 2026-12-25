#include "features/apps/tui/apps_plugin.hpp"

#include "features/apps/tui/app_detail_page.hpp"
#include "features/apps/tui/apps_page.hpp"
#include "features/apps/tui/apps_section.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/menus/go_menu.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::features {

void AppsTuiPlugin::install(tui::App& app) {
  model_ = std::make_unique<core::AppsModel>(app.store(), app.bus());
  app.navigator().route("apps", [this, &app](const core::Params&) { return std::make_unique<AppsPage>(*model_, app.robots(), app.window(), app.ui()); });
  app.navigator().route("apps.detail", [this](const core::Params& p) {
    return std::make_unique<AppDetailPage>(*model_, p.get<std::string>("id"), p.get<std::string>("label"));
  });
  app.window().main_menu().add<tui::GoMenu>(menu_key_, tr("Apps (all apps, targets, delay)"), app.window(),
                                            [&app] { return app.navigator().make("apps"); });
  app.window().left().add<AppsSection>(0, *model_, app.robots(), app.window(), app.ui());
}

}  // namespace srf_viz::features
