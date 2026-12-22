#pragma once
// 기본 상단 상태바 (옛 CLI TopStateBar): 줄 0 = 연결 · 보는 로봇. 플러그인 칸은 줄 1 부터.
#include <functional>

#include "srf_viz/tui/bars/state/state_bar.hpp"

namespace srf_engine {
class Context;
}
namespace srf_viz::core {
class Robots;
class Store;
}

namespace srf_viz::tui {

class TopStateBar final : public StateBar {
 public:
  TopStateBar(srf_engine::Context& context, const core::Store& store, core::Robots& robots, std::function<void()> choose_robot);
};

}  // namespace srf_viz::tui
