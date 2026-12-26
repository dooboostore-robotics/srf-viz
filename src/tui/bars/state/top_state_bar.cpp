#include "srf_viz/tui/bars/state/top_state_bar.hpp"

#include <utility>

#include "srf_viz/tui/bars/state/connection_state.hpp"
#include "srf_viz/tui/bars/state/app_state.hpp"

namespace srf_viz::tui {

TopStateBar::TopStateBar(srf_engine::Context& context, const core::Store& store, core::Robots& apps, std::function<void()> choose_app) {
  add<ConnectionState>(0, context, store);
  add<AppState>(0, apps, std::move(choose_app));
}

}  // namespace srf_viz::tui
