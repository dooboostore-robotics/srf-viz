#pragma once
// srf-viz 기본 기능을 플러그인 등록부에 더한다 (등록 순서 = 메인 메뉴 순서). 프로젝트 main 은 이것 뒤에 자기 것을 더한다.
#include "srf_viz/tui/plugin_registry.hpp"

namespace srf_viz::features {

class DefaultTuiPlugins {
 public:
  static void add_to(tui::PluginRegistry& registry);
};

}  // namespace srf_viz::features
