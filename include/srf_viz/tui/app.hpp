#pragma once
// 조립 루트 (Composition Root · Facade): Store · services (토픽 · 서비스 · 액션) · Robots · Frames · 지도 · Navigator · Window · Ui · 플러그인을 만들고 잇는다.
// 플러그인에 주는 유일한 입구. 멤버 순서가 곧 수명 순서다 (뒤에 것이 먼저 사라진다).
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "srf_engine/context.hpp"
#include "srf_engine/util/i18n/table.hpp"
#include "srf_viz/core/queue_dispatcher.hpp"
#include "srf_viz/core/frames.hpp"
#include "srf_viz/core/map/map_scene.hpp"
#include "srf_viz/core/models/e_stop/e_stop_model.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/core/services/action_service.hpp"
#include "srf_viz/core/services/service_service.hpp"
#include "srf_viz/core/services/topic_service.hpp"
#include "srf_viz/core/store.hpp"
#include "srf_viz/core/worker.hpp"
#include "srf_viz/tui/plugin.hpp"
#include "srf_viz/tui/ui.hpp"
#include "srf_viz/tui/window.hpp"

namespace srf_viz::tui {

struct AppOptions {
  std::string title = "srf";
  std::string fixed_frame = "map";
};

class App {
 public:
  App(srf_engine::Context& context, AppOptions options = {});
  ~App();
  App(const App&) = delete;
  App& operator=(const App&) = delete;

  [[nodiscard]] srf_engine::Context& context() { return context_; }
  [[nodiscard]] core::QueueDispatcher& dispatcher() { return dispatcher_; }
  [[nodiscard]] core::Robots& robots() { return apps_; }
  [[nodiscard]] core::Store& store() { return store_; }
  [[nodiscard]] core::Frames& frames() { return frames_; }
  // 로봇과 주고받는 길: 토픽 · 서비스 · 액션. 그 밖의 막히는 일 (파일 복사, 여러 번 부르는 일) 은 worker
  [[nodiscard]] core::TopicService& topics() { return topics_; }
  [[nodiscard]] core::ServiceService& services() { return services_; }
  [[nodiscard]] core::ActionService& actions() { return actions_; }
  [[nodiscard]] core::Worker& worker() { return worker_; }
  // 모든 지도 화면이 같이 쓰는 지도 (플러그인이 겹침을 더한다)
  [[nodiscard]] core::MapScene& map() { return map_; }
  [[nodiscard]] Navigator& navigator() { return navigator_; }
  [[nodiscard]] Window& window() { return window_; }
  [[nodiscard]] Ui& ui() { return ui_; }

  void install(std::unique_ptr<Plugin> plugin);
  // 플러그인의 글이 있는 폴더 (default.yaml · ko.yaml …): install() 의 맨 처음에 (web · Qt add_lang)
  void add_lang(const std::string& folder) { srf_engine::i18n::add_folder(folder); }
  [[nodiscard]] std::vector<PluginInfo> plugins() const;

  // 화면 스레드에서 자주 (0.1 s): peer 목록 · 쌓인 알림 · 화면 tick
  void tick();
  // 대상 고르기 창 (t 키 · 텔레옵의 t): Space 대상 · Enter 확인 · 줄마다 E-STOP 과 풀기.
  //   ★ 기준은 Apps (Enter → ★ 기준으로) · 왼쪽 개요 Enter 로 바꾼다
  //   shortcut: 웹 · Qt 의 줄마다 ★ · rtt · 마지막 수신은 아직 없다 — core TargetsDialogModel 에 더할 것
  void open_targets();
  // 언어 고르기 창 (L 키). 이 실행에만: 다음에는 --lang 이나 시스템의 언어로 뜬다
  void open_languages();

 private:
  srf_engine::Context& context_;
  core::QueueDispatcher dispatcher_;
  core::Robots apps_;
  core::Store store_;
  core::Frames frames_;
  core::TopicService topics_;
  core::Worker worker_;
  core::ServiceService services_;
  core::ActionService actions_;
  core::EStopModel e_stop_;
  DialogId targets_ = 0;           // 대상 고르기 창 (닫혔으면 find 가 없다고 한다)
  std::set<std::uint64_t> resets_;  // 풀라고 했고 아직 풀리지 않은 로봇
  core::MapScene map_;
  Navigator navigator_;
  Window window_;
  Ui ui_;
  std::vector<std::unique_ptr<Plugin>> plugins_;
};

}  // namespace srf_viz::tui
