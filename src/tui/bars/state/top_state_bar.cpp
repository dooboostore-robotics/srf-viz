#include "srf_viz/tui/bars/state/top_state_bar.hpp"

#include <utility>

#include "srf_viz/tui/bars/state/connection_state.hpp"
#include "srf_viz/tui/bars/state/robot_state.hpp"

namespace srf_viz::tui {

TopStateBar::TopStateBar(srf_engine::Context& context, const core::Store& store, core::Robots& robots, std::function<void()> choose_robot) {
  add<ConnectionState>(0, context, store);
  add<RobotState>(0, robots, std::move(choose_robot));
}

}  // namespace srf_viz::tui
