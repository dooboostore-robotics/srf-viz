#include "srf_viz/tui/launch/launcher.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>

#include "srf_engine/app.hpp"
#include "srf_engine/app_config.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/launch/stderr_redirect.hpp"
#include "srf_viz/tui/terminal.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

int Launcher::run() {
  // 고른 플러그인이 다 있는지 먼저 (화면을 띄운 뒤에 실패하지 않게)
  const auto ids = options_.plugins.empty() ? registry_.default_ids() : options_.plugins;
  for (const auto& id : ids) {
    if (!registry_.has(id)) {
      std::fputs(i18n::text("srf-viz.launcher.viz_tui_no_such_plugin", id).c_str(), stderr);
      return 1;
    }
  }

  srf_engine::net::PeerNetworkOptions network;
  network.trust_known_apps = true;  // 보기만 하는 App: 이 viz 에 목록 (clients) 이 있어도, 공개키를 아는 로봇의 지도 · 스캔을 받는다
  network.standby = true;  // 붙을 서버 없이 켜도 화면에서 붙고, 다른 App 이 붙어 오게 한다
  network.name = "srf_viz_tui";
  for (const auto& server : options_.servers.empty() ? std::vector<std::string>{"127.0.0.1:9000"} : options_.servers) network.servers.emplace_back(server, options_.server_public_key);
  network.secret_key = options_.secret_key;
  // 뷰어는 끝점: 로봇 여러 대에 붙어도 로봇끼리 토픽을 넘겨 주는 허브가 되지 않게 (12 MB/s 를 넘겨 조종 명령이 밀렸다).
  //   --peer-port 로 다른 앱이 이 뷰어를 거쳐 로봇에 붙을 때만 중계한다 (--config 의 network.relay 가 있으면 그것)
  network.relay.enabled = options_.peer_port != 0;
  try {
    (options_.config.empty() ? srf_engine::AppConfig() : srf_engine::AppConfig::load(options_.config)).add_tool_network(network, options_.peer_port != 0, options_.security);  // security · secret_key_file · clients · servers · apps
  } catch (const std::exception& error) {
    std::fprintf(stderr, "[viz-tui] %s\n", srf_viz::i18n::local_message(error).c_str());
    return 1;
  }
  if (options_.peer_port != 0) {  // 다른 srf 앱이 이 viz 를 거쳐 로봇에 붙는다 (--config 의 network.clients 에 적은 것만, security: false 면 누구나)
    network.host = "0.0.0.0";
    network.port = options_.peer_port;
    network.announce = false;
  }

  const std::string log_path = (std::filesystem::temp_directory_path() / "srf_viz_tui.log").string();
  int code = 0;
  {
    StderrRedirect redirect(log_path);
    auto context = options_.context;
    context.network = network;
    srf_engine::App engine(nullptr, context);
    App app(engine.context(), {.title = options_.title, .fixed_frame = options_.fixed_frame});
    for (const auto& id : ids) app.install(registry_.create(id));
    code = InteractiveTerminal().run(app);
  }
  if (code != 0) std::cerr << std::ifstream(log_path).rdbuf();
  std::fputs(i18n::text("srf-viz.launcher.viz_tui_log_of_the", log_path).c_str(), stderr);
  return code;
}

}  // namespace srf_viz::tui
