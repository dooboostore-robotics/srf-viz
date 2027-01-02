#pragma once

#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "srf_engine/util/i18n/table.hpp"
#include "srf_viz/core/models/e_stop/e_stop_model.hpp"
#include "srf_viz/web/context_link.hpp"
#include "srf_viz/web/viz_web_plugins.hpp"
#include "srf_viz/web/web_rpc.hpp"

#ifndef SRF_VIZ_WEB_ROOT
#define SRF_VIZ_WEB_ROOT "artifacts/web"
#endif

namespace srf_engine {
class Context;
}

namespace srf_viz::web {

class HttpServer;
class TlsContext;

struct VizWebOptions {
  std::string robot_host = "127.0.0.1";
  std::uint16_t robot_port = 9000;
  std::optional<bool> security;  // --security on|off. 안 주면 --config 의 network.security, 그것도 없으면: 붙기만 할 때는 열쇠를 줬으면 켬, 아니면 끔 (--peer-port 를 열면서 열쇠 · clients 만 적으면 뜨지 않는다) (AppConfig::add_tool_network)
  std::string secret_key;  // 이 게이트웨이의 비밀키 (--secret-key-file)
  std::string server_public_key;  // 붙을 App 의 공개키 (--server-public-key). --peer-port 로 붙어도 되는 App 은 --config 의 network.clients
  // App 설정 파일 (--config, 보통 <App 폴더>/configs/app.yaml). VizWeb 은 읽지 않는다 — App main 이 AppConfig::load 로 읽어
  //   packages 를 Context::Options::packages 에 넣는다 (/package/… 메시). 비우면 설정 없음
  std::string config;
  std::string bind_address = "127.0.0.1";  // 이 PC 만. 다른 기기에도 열려면 0.0.0.0 (--bind) — 다른 기기는 PIN 을 넣는다
  std::uint16_t port = 8080;
  // --https FOLDER: --make-certificate 로 만든 폴더 (server.key · server.crt · authority.crt). 비우면 HTTP
  std::string https_folder;
  // 다른 srf 앱 (object-detector 등) 이 이 게이트웨이에 붙을 peer 포트 (--peer-port, 0 = 받지 않는다). 붙은 앱은 로봇 토픽 · 서비스 · 액션을
  //   이 게이트웨이를 거쳐 받는다 (srf-engine 중계) — 로봇은 PC 쪽으로 한 번만 보낸다
  std::uint16_t peer_port = 0;
  std::string www_root = SRF_VIZ_WEB_ROOT;
  // 프로젝트 www. core www보다 먼저 찾는다 (프로젝트 JS/파일 우선).
  std::string overlay_root;
  // 코어가 스스로 만드는 뷰 (탭). 기본은 2D(map) · 3D — 로봇 한 대를 그리는 화면이다. 비우면 코어는 뷰를 하나도 만들지 않고, 플러그인이 addView 로 직접 만든다
  // (여러 로봇을 다루는 프로젝트처럼 기본 뷰가 안 맞을 때).
  std::vector<std::string> builtin_views{"map", "3d"};
  // 브라우저로 내보낼 토픽. 비우면 VizWeb이 기본 목록을 채운다.
  // 프로젝트/플러그인은 여기에 자기 토픽을 추가하면 된다.
  std::vector<ContextLink::TopicSpec> forward_topics;
};

// 웹 Viz 게이트웨이의 조립/수명주기. main.cpp는 인자만 파싱해서 이 클래스를 실행한다.
// initialize()가 등록된 플러그인을 만들고 configure()를 부른 다음 (토픽·RPC·www 폴더) 서비스를 시작한다.
// Context/PeerNetwork는 app main의 App이 소유하고, VizWeb은 ContextLink로 로컬 토픽을
// 브라우저 프레임으로 중계한다.
class VizWeb final : private VizWebHost {
 public:
  VizWeb(VizWebOptions options, VizWebPluginRegistry registry, srf_engine::Context& context);
  ~VizWeb() override;

  VizWeb(const VizWeb&) = delete;
  VizWeb& operator=(const VizWeb&) = delete;

  [[nodiscard]] bool initialize(std::string& error);
  int run();
  void stop();

  [[nodiscard]] std::uint16_t port() const;
  [[nodiscard]] bool connected() const;
  [[nodiscard]] const VizWebOptions& options() const { return options_; }
  [[nodiscard]] const VizWebPluginRegistry& plugins() const { return registry_; }
  // 프로젝트 main이 MoveIt/RL 같은 추가 RPC를 등록할 수 있다.
  [[nodiscard]] WebRpc& rpc() override { return *rpc_; }

 private:
  struct TopicEntry {
    ContextLink::TopicSpec spec;
    bool subscribed = false;
    std::string source = "core";
  };

  // VizWebHost (플러그인 configure()용)
  srf_engine::Context& context() override { return *context_; }
  void add_topic(const ContextLink::TopicSpec& topic) override;
  void add_www(const std::string& folder) override;
  void add_lang(const std::string& folder) override { srf_engine::i18n::add_folder(folder); }

  void shutdown();
  void show_pin() const;
  void register_topic_rpc();
  void register_e_stop_rpc();
  bool register_topic(const ContextLink::TopicSpec& spec, const std::string& source,
                      bool subscribe, std::string& error);
  bool set_topic_subscription(const std::string& name, bool subscribe, std::string& error);
  [[nodiscard]] srf_engine::Json topic_list_json() const;

  VizWebOptions options_;
  VizWebPluginRegistry registry_;
  std::vector<std::unique_ptr<IVizWebPlugin>> plugins_;  // rpc_보다 먼저 선언 — RPC 핸들러가 플러그인을 잡고 있을 수 있다
  std::vector<std::string> plugin_www_;
  std::string manifest_;
  srf_engine::Context* context_ = nullptr;
  std::unique_ptr<ContextLink> link_;
  std::shared_ptr<const TlsContext> tls_;  // --https 일 때만
  std::unique_ptr<HttpServer> server_;
  core::EStopModel e_stop_;  // rpc_ 보다 먼저: 처리기가 쓴다
  std::unique_ptr<WebRpc> rpc_;
  mutable std::mutex topics_mutex_;
  std::map<std::string, TopicEntry> topics_;
  std::atomic<bool> stop_{false};
  std::atomic<bool> app_connected_{false};
  bool initialized_ = false;
};

}  // namespace srf_viz::web
