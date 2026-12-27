#pragma once

// 켜진 viz 에서 더하고 뺀 서버를 설정 파일 (--config) 의 network.servers 에도 남긴다: 다음에 켤 때도 붙는다.
//   사람이 적은 글 (주석 · 차례) 은 그대로 두고 그 서버의 줄만 고친다 (yaml::save_update)

#include <string>

#include "srf_engine/context.hpp"
#include "srf_engine/net/net_peer.hpp"

namespace srf_viz::core {

// network.servers.<이름> 으로 적는다 (이름이 비면 주소). 같은 이름이 있으면 주소 · 열쇠 · connect 만 바꾼다. 못 쓰면 std::exception
void keep_server(const std::string& config, const srf_engine::net::PeerServer& server);
// 그 이름의 줄을 뺀다. 이 파일에 없으면 (명령줄로 준 것 · extends 로 물려받은 것) false
bool forget_server(const std::string& config, const std::string& name);

// "나에게 붙어 줘": 닿는 App (꼬리표 "이름#id") 의 app/add_server 에 이 viz 의 주소 · 공개키를 준다. 그 App 이 이 viz 로 붙은 뒤, 이쪽에서 그 App 으로 붙어 가던 것은 뗀다 (같은 것이 두 번 오가지 않게).
//   돌려주는 것은 알려 준 주소. 안 되면 까닭을 던진다 (std::exception): 이 viz 가 문을 열지 않았다 (--peer-port) · 보안이 꺼져 그 문이 없다 · 그 App 이 붙지 못했다 …
//   그 App 을 다시 켤 때까지만이다 (nodes::AppNode)
std::string ask_to_connect(srf_engine::Context& context, const std::string& app, const std::string& public_key);

}  // namespace srf_viz::core
