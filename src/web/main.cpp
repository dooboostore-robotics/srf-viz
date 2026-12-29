#include <cstdio>
#include <string>
#include <utility>

#include "srf_engine/app.hpp"
#include "srf_engine/app_config.hpp"
#include "srf_viz/web/viz_web.hpp"
#include "srf_viz/web/viz_web_cli.hpp"
#include "srf_viz/web/viz_web_plugins.hpp"
#include "srf_viz/core/i18n.hpp"

int main(int argc, char** argv) {
  srf_viz::web::VizWebOptions options;
  bool help = false;
  std::string error;
  if (!srf_viz::web::parse_viz_web_options(argc, argv, options, help, error)) {
    std::fprintf(stderr, "[viz-web] %s\n", error.c_str());
    return 1;
  }
  if (help) {
    return 0;
  }

  // Core web viewer plugins. Driving (teleop) comes from srf-teleop's viz/web, navigation / map panels come from srf-nav's viz/web, map markers from srf-map's, the schedule
  // from srf-scheduler's; project gateways add those and their own.
  srf_viz::web::VizWebPluginRegistry registry;
  srf_viz::web::register_web_plugins(registry, {"diagnostics", "apps"});

  srf_engine::net::PeerNetworkOptions network;
  network.trust_known_apps = true;  // 보기만 하는 App: 이 viz 에 목록 (clients) 이 있어도, 공개키를 아는 로봇의 지도 · 스캔을 받는다
  network.standby = true;  // 붙을 서버 없이 켜도 화면에서 붙고, 다른 App 이 붙어 오게 한다
  network.name = "srf_viz_web";
  if (!options.robot_host.empty()) {
    network.add_server(options.robot_host, options.robot_port, options.server_public_key);
  }
  network.secret_key = options.secret_key;
  network.relay.enabled = options.peer_port != 0;  // 다른 앱이 이 viz 를 거쳐 붙을 때만 중계 (--config 의 network.relay 가 있으면 그것)
  try {
    (options.config.empty() ? srf_engine::AppConfig() : srf_engine::AppConfig::load(options.config)).add_tool_network(network, options.peer_port != 0, options.security);  // security · secret_key_file · clients · servers · apps
  } catch (const std::exception& exception) {
    std::fprintf(stderr, "[viz-web] %s\n", srf_viz::i18n::local_message(exception).c_str());
    return 1;
  }
  if (options.peer_port != 0) {  // 다른 srf 앱이 이 게이트웨이를 거쳐 로봇에 붙는다 (--config 의 network.clients 에 적은 것만, security: false 면 누구나)
    network.host = "0.0.0.0";
    network.port = options.peer_port;
    network.announce = false;
  }
  srf_engine::App app(nullptr, network);
  srf_viz::web::VizWeb web(std::move(options), std::move(registry), app.context());
  if (!web.initialize(error)) {
    std::fprintf(stderr, "[viz-web] %s\n", error.c_str());
    return 1;
  }
  return web.run();
}
