#pragma once

#include "srf_viz/web/viz_web_plugins.hpp"

namespace srf_viz::web {

// 진단 패널 (/plugins/diagnostics.js): 화면은 artifacts/web/src/plugins/diagnostics.ts, 여기서는 diagnostics_agg · diagnostics_toplevel_state 를 중계한다.
// diagnostics 는 다른 패널도 쓰는 코어 토픽이라 원래대로 코어가 중계한다.
class DiagnosticsWebPlugin final : public VizWebPlugin {
 public:
  DiagnosticsWebPlugin();
  void configure(VizWebHost& host) override;
};

}  // namespace srf_viz::web
