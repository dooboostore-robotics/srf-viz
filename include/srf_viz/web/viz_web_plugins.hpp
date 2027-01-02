#pragma once

// 웹 Viz 플러그인 API. viz/qt의 IVizPlugin/VizHost와 같은 모양이다:
// 플러그인은 C++ 클래스 하나 (configure()에서 토픽·RPC·www 폴더를 붙인다) + 브라우저가 import하는 JS 모듈 하나.
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "srf_viz/web/context_link.hpp"

namespace srf_engine {
class Context;
}

namespace srf_viz::web {

class WebRpc;

// 웹 Viz의 JS 플러그인 한 개. module은 브라우저가 import할 경로다.
struct VizWebPluginInfo {
  std::string name;
  std::string title;  // 글의 키, 또는 글 그대로. 키는 configure() 뒤에 푼다
  std::string module;
  std::map<std::string, std::string> options{};  // App 이 정한 값 — JS 의 default[이름](host, entry) 에 entry.options 로 간다
};

// 코어가 플러그인에 주는 최소 API. configure()에서 쓴다 (게이트웨이가 서비스를 시작하기 전).
class VizWebHost {
 public:
  virtual ~VizWebHost() = default;

  virtual srf_engine::Context& context() = 0;
  // 브라우저 → 게이트웨이 RPC 핸들러를 붙인다.
  virtual WebRpc& rpc() = 0;
  // 토픽을 브라우저로 중계한다 (VizWebOptions::forward_topics에 합쳐진다. 같은 이름이면 덮어쓴다).
  virtual void add_topic(const ContextLink::TopicSpec& topic) = 0;
  // 정적 파일 폴더를 더한다. 찾는 순서: overlay_root(앱 www) → 플러그인 폴더들(더한 순서) → 코어 www.
  virtual void add_www(const std::string& folder) = 0;
  // 플러그인의 글이 있는 폴더 (default.yaml · ko.yaml …). Qt 의 VizHost, 터미널의 App 에도 같은 것이 있다
  virtual void add_lang(const std::string& folder) = 0;
};

class IVizWebPlugin {
 public:
  virtual ~IVizWebPlugin() = default;
  [[nodiscard]] virtual VizWebPluginInfo info() const = 0;
  virtual void configure(VizWebHost& host) { (void)host; }
};

// 편의 베이스: info()를 들고 있다. 플러그인은 필요하면 configure()만 구현한다.
class VizWebPlugin : public IVizWebPlugin {
 public:
  explicit VizWebPlugin(VizWebPluginInfo info) : info_(std::move(info)) {}
  [[nodiscard]] VizWebPluginInfo info() const final { return info_; }

 private:
  VizWebPluginInfo info_;
};

using VizWebPluginFactory = std::function<std::unique_ptr<IVizWebPlugin>()>;

// main이 등록한 플러그인만 /plugins.json에 노출된다. 기본은 빈 레지스트리다.
class VizWebPluginRegistry {
 public:
  // 추가한 순서 = 탭 순서. 같은 id를 다시 더하면 자리는 그대로 두고 바꾼다.
  void add(const std::string& id, VizWebPluginFactory factory) {
    if (factories_.find(id) == factories_.end()) {
      order_.push_back(id);
    }
    factories_[id] = std::move(factory);
  }

  // JS만 있는 플러그인 (C++ 쪽 configure가 필요 없을 때).
  void add(std::string name, std::string title, std::string module) {
    const std::string id = name;
    add(id, [info = VizWebPluginInfo{std::move(name), std::move(title), std::move(module)}] {
      return std::make_unique<VizWebPlugin>(info);
    });
  }

  [[nodiscard]] std::unique_ptr<IVizWebPlugin> create(const std::string& id) const {
    const auto found = factories_.find(id);
    return found == factories_.end() ? nullptr : found->second();
  }

  // 추가한 순서.
  [[nodiscard]] const std::vector<std::string>& ids() const { return order_; }

 private:
  std::map<std::string, VizWebPluginFactory> factories_;
  std::vector<std::string> order_;
};

// 브라우저가 fetch하는 plugins.json 본문 (플러그인들의 info()).
[[nodiscard]] std::string manifest_json(const std::vector<std::unique_ptr<IVizWebPlugin>>& plugins);

// Registers only the core web plugins named in ids (diagnostics, apps). Driving (teleop) comes from srf-teleop's viz/web, saved maps and map markers (maps, markers) from srf-map's
// viz/web, the schedule (scheduler) from srf-scheduler's viz/web.
// An empty list registers nothing. Navigation panels (slam, navigation, mapeditor) come from srf-nav's
// viz/web, machine resources and the web terminal (resources) from srf-system-agent's viz/web; project plugins are added by the project's main.
void register_web_plugins(VizWebPluginRegistry& registry, const std::vector<std::string>& ids);

}  // namespace srf_viz::web
