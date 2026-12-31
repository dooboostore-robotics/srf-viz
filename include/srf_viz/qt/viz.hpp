#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "srf_engine/context.hpp"
#include "srf_engine/net/net_peer.hpp"
#include "srf_viz/qt/viz_plugin.hpp"

class QTimer;

namespace srf_viz::qt {

class VizWindow;

struct VizOptions {
  std::string server;              // HOST[:PORT], 비어 있으면 로컬
  std::optional<bool> security;  // --security on|off. 안 주면 --config 의 network.security, 그것도 없으면: 붙기만 할 때는 열쇠를 줬으면 켬, 아니면 끔 (--peer-port 를 열면서 열쇠 · clients 만 적으면 뜨지 않는다) (AppConfig::add_tool_network)
  std::string secret_key;          // 이 뷰어의 비밀키 (--secret-key-file)
  std::string server_public_key;          // 붙을 App 의 공개키 (--server-public-key). --peer-port 로 붙어도 되는 App 은 --config 의 network.clients
  std::string config;              // App 설정 파일 (--config) — App main 이 AppConfig::load 로 읽어 packages 를 Context::Options 에 넣는다. 비우면 없음
  std::string fixed_frame = "odom";
  std::string tab = "3d";
  bool open_tab = false;           // --tab 을 주었다: 닫아 둔 보기여도 다시 연다. 기본 탭은 닫아 둔 것을 열지 않는다
  std::string screenshot;          // 비어 있으면 스크린샷 없음
  std::vector<std::string> plugins;
  bool builtin_views = true;       // 2D · 3D are the first tabs. false (a viewer of several Apps): they come after the tab "Apps" (web builtin_views)
  double duration = 2.0;           // screenshot 대기 시간
  double distance = 0.0;           // 카메라 거리 (0 = 기본)
  std::uint16_t peer_port = 0;     // 0 이 아니면 다른 srf 앱이 이 Viz 를 거쳐 로봇에 붙는다 (viz-web --peer-port 와 같다)
};

// VizOptions::server를 App의 PeerNetwork 설정으로 바꾼다.
// app main이 App을 만들 때 사용하고, Viz 자체는 네트워크를 소유하지 않는다.
[[nodiscard]] srf_engine::net::PeerNetworkOptions peer_network_options(const VizOptions& options);

// Viz 애플리케이션의 조립/수명주기. main.cpp는 인자만 파싱해서 이 클래스를 실행한다.
// Context/App은 app main이 소유하고 Viz는 빌려 쓴다. VizWindow/플러그인/상태 타이머/스크린샷을 소유한다.
class Viz {
 public:
  Viz(srf_engine::Context& context, VizOptions options, VizPluginRegistry registry = {});
  ~Viz();

  Viz(const Viz&) = delete;
  Viz& operator=(const Viz&) = delete;

  [[nodiscard]] bool initialize(std::string& error);
  int run();
  [[nodiscard]] VizWindow& window() { return *window_; }

 private:
  void update_connection_status();

  srf_engine::Context* context_ = nullptr;
  VizOptions options_;
  VizPluginRegistry registry_;
  std::unique_ptr<VizWindow> window_;
  QTimer* status_timer_ = nullptr;
  bool initialized_ = false;
};

}  // namespace srf_viz::qt
