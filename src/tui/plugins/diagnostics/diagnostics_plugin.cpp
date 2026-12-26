#include "tui/plugins/diagnostics/diagnostics_plugin.hpp"

#include "tui/plugins/diagnostics/diag_state.hpp"
#include "tui/plugins/diagnostics/diagnostics_page.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/menus/go_menu.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::features {

void DiagnosticsTuiPlugin::install(tui::App& app) {
  model_ = std::make_unique<core::DiagnosticsModel>(app.store(), app.robots());
  app.navigator().route("diagnostics", [this, &app](const core::Params&) { return std::make_unique<DiagnosticsPage>(*model_, app.ui()); });
  app.window().main_menu().add<tui::GoMenu>(menu_key_, i18n::tr_later("srf-viz.common.diagnostics"), app.window(), [&app] { return app.navigator().make("diagnostics"); });
  app.window().state_bar().add<DiagState>(1, *model_, app.window());
}

}  // namespace srf_viz::features
