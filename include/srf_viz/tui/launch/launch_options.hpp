#pragma once
// 실행 옵션 (명령줄에서). 로봇 여러 대 = --robot 을 여러 번.
#include <cstdint>
#include <string>
#include <vector>

namespace srf_viz::tui {

struct LaunchOptions {
  std::vector<std::string> robots;   // "host:port" — 비면 127.0.0.1:9000
  std::string token;                 // --robot 들의 토큰 (--token-file)
  std::string peer_token;            // 이 뷰어의 토큰: --peer-port 로 붙어 오려면 알아야 한다 (--peer-token-file)
  std::uint16_t peer_port = 0;       // 0 이 아니면 다른 srf 앱이 이 viz 를 거쳐 로봇에 붙는다
  std::vector<std::string> plugins;  // 비면 기본으로 켜는 플러그인 전부
  std::string title = "srf viz";
  std::string fixed_frame = "map";
};

}  // namespace srf_viz::tui
