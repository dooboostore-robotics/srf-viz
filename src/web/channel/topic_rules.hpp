#pragma once

#include <string>

#include "web/channel/web_socket_session.hpp"

// 토픽 이름마다의 보내는 규칙. 이름은 "토픽" 또는 "토픽\0이름#id" (낸 앱 — context_link.cpp): 규칙은 앞 토픽 이름으로 판단하고,
// 캐시 · 합치기 · 속도 제한의 키는 전체 이름이라 앱마다 따로 센다.
namespace srf_viz::web::topic_rules {

std::string base_topic(const std::string& wire);
// 브라우저로 내보내는 최대 주기(ms). 0 = 제한 없음. 렌더가 60fps면 그 이상은 의미가 없다.
int throttle_period_ms(const std::string& wire);
// 늦게 붙은 브라우저에 줄 마지막 것을 들고 있을 토픽
bool cacheable(const std::string& wire);
// 이 토픽의 프레임을 줄에 세우는 법. newest: 기다리던 (보내던) 옛 것을 대신한다 (latched)
WebSocketSession::Delivery delivery(const std::string& wire, bool keep, bool newest = false);

}  // namespace srf_viz::web::topic_rules
