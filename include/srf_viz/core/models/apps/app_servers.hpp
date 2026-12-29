#pragma once

// 켜진 viz 에서 더하고 뺀 서버를 설정 파일 (--config) 의 network.servers 에도 남긴다: 다음에 켤 때도 붙는다.
//   사람이 적은 글 (주석 · 차례) 은 그대로 두고 그 서버의 줄만 고친다 (yaml::save_update)

#include <string>

#include "srf_engine/net/net_peer.hpp"

namespace srf_viz::core {

// network.servers.<이름> 으로 적는다 (이름이 비면 주소). 같은 이름이 있으면 주소 · 열쇠 · connect 만 바꾼다. 못 쓰면 std::exception
void keep_server(const std::string& config, const srf_engine::net::PeerServer& server);
// 그 이름의 줄을 뺀다. 이 파일에 없으면 (명령줄로 준 것 · extends 로 물려받은 것) false
bool forget_server(const std::string& config, const std::string& name);

}  // namespace srf_viz::core
