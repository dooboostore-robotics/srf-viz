#pragma once

#include "srf_viz/web/viz_web_plugins.hpp"

namespace srf_viz::web {

// Apps 탭 (/plugins/apps.js): srf/apps 토픽 (App 마다 2 초마다 자기 소개 — 연결 · 왕복 지연 · 속도) 을 중계하고,
// apps/detail {id} RPC 로 그 App 의 srf/apps/<id> (내는 토픽 · 구독 · 서비스) 를 준다.
class AppsWebPlugin final : public VizWebPlugin {
 public:
  AppsWebPlugin();
  void configure(VizWebHost& host) override;
};

}  // namespace srf_viz::web
