#include "tui/plugins/log/log_plugin.hpp"

#include <utility>

#include "tui/plugins/log/log_alert_state.hpp"
#include "tui/plugins/log/log_page.hpp"
#include "srf_viz/core/models/log/log_model.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/menus/go_menu.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::features {

LogTuiPlugin::LogTuiPlugin(std::string menu_key) : menu_key_(std::move(menu_key)) {}

LogTuiPlugin::~LogTuiPlugin() = default;

void LogTuiPlugin::install(tui::App& app) {
  model_ = std::make_unique<core::LogModel>(app.store());
  app.navigator().route("log", [this, &app](const core::Params&) { return std::make_unique<LogPage>(*model_, app.robots()); });
  app.window().main_menu().add<tui::GoMenu>(menu_key_, std::string(tr("srf-viz.log.log")) + " (rosout)", app.window(), [&app] { return app.navigator().make("log"); });
  app.window().state_bar().add<LogAlertState>(1, *model_, app.robots(), [&app] { app.window().navigate("log"); });
}

}  // namespace srf_viz::features
