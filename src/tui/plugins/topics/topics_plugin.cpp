#include "tui/plugins/topics/topics_plugin.hpp"

#include <memory>

#include "tui/plugins/topics/topics_page.hpp"
#include "tui/plugins/topics/topics_section.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/menus/go_menu.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::features {

void TopicsTuiPlugin::install(tui::App& app) {
  const auto model = std::make_shared<core::TopicsModel>(app.store());
  app.navigator().route("topics", [&app, model](const core::Params& p) {
    return std::make_unique<TopicsPage>(app.store(), app.worker(), app.robots(), model, p.get<std::string>("name"));
  });
  app.window().main_menu().add<tui::GoMenu>(menu_key_, i18n::tr_later("srf-viz.topics.topics_list_content"), app.window(), [&app] { return app.navigator().make("topics"); });
  app.window().left().add<TopicsSection>(1, model, app.robots(), app.window());
}

}  // namespace srf_viz::features
