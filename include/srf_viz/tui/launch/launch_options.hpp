#pragma once
// 실행 옵션 (명령줄에서). App 여럿 = --server 를 여러 번.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "srf_engine/context.hpp"

namespace srf_viz::tui {

struct LaunchOptions {
  std::vector<std::string> servers;   // "host:port" — 비면 127.0.0.1:9000
  std::optional<bool> security;  // --security on|off. 안 주면 --config 의 network.security, 그것도 없으면: 붙기만 할 때는 열쇠를 줬으면 켬, 아니면 끔 (--peer-port 를 열면서 열쇠 · clients 만 적으면 뜨지 않는다) (AppConfig::add_tool_network)
  std::string secret_key;            // 이 뷰어의 비밀키 (--secret-key-file)
  std::string server_public_key;            // --server 의 공개키 (--server-public-key, App 이 하나일 때). 여럿이면 --config 의 network.servers 에 App 마다
  std::string config;                // app.yaml (--config): network 절만 쓴다. --peer-port 로 붙어도 되는 App 은 그 clients
  std::uint16_t peer_port = 0;       // 0 이 아니면 다른 srf 앱이 이 viz 를 거쳐 로봇에 붙는다
  std::vector<std::string> plugins;  // 비면 기본으로 켜는 플러그인 전부
  std::string title = "srf viz";
  std::string fixed_frame = "map";
  srf_engine::Context::Options context;  // 앱의 main 이 채운다 (스레드 · remappings · packages). network 는 위의 것으로 덮는다
};

}  // namespace srf_viz::tui
