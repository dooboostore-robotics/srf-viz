#include "srf_viz/tui/app.hpp"

#include <algorithm>
#include <cstdio>

#include "srf_viz/tui/bars/state/top_state_bar.hpp"
#include "srf_viz/tui/menus/go_menu.hpp"
#include "srf_viz/tui/pages/main_menu.hpp"
#include "srf_viz/tui/views/map_view.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

App::App(srf_engine::Context& context, AppOptions options)
    : context_(context),
      robots_(context, dispatcher_),
      store_(context, dispatcher_, robots_),
      frames_(store_, robots_),
      bus_(context, dispatcher_, robots_),
      window_(navigator_, options.title, std::make_unique<MainMenu>(context, robots_, [this] { return window_.state_bar().lines(); }),
              std::make_unique<TopStateBar>(context, store_, robots_, [this] { open_targets(); }), std::make_unique<MapView>(map_)),
      ui_(window_) {
  frames_.set_fixed_frame(options.fixed_frame);
  map_.set_crosshair(true);  // 키로 찍는 화면

  // 머리 줄 오른쪽 끝 = 대상 "★ robot1(…) +1 (t)" (웹 · Qt 와 같다). 커서 좌표 · 따라가기는 지도 정보 줄에 있다
  window_.set_header([this] {
    const std::string text = robots_.targets_text();
    return text.empty() ? std::string() : i18n::text("srf-viz.app.targets_t", text.c_str());
  });
  // r = 어디서나 ★ 기준 따라가기 (웹 viz 의 follow) · t = 대상 고르기
  window_.set_global_key([this](const core::Key& key) {
    if (key == "t") {
      open_targets();
      return true;
    }
    if (!(key == "r")) return false;
    map_.set_following(!map_.following());
    return true;
  });
}

App::~App() {
  for (auto it = plugins_.rbegin(); it != plugins_.rend(); ++it) (*it)->uninstall();
  plugins_.clear();
}

void App::install(std::unique_ptr<Plugin> plugin) {
  if (!plugin) return;
  plugin->install(*this);
  plugins_.push_back(std::move(plugin));
  // 플러그인 탭 글자가 겹치면 뒤 것은 글자로 못 연다 — 바로 보이게 알린다
  for (const auto& key : window_.main_menu().duplicate_keys()) window_.toast(i18n::text("srf-viz.app.menu_key_used_twice", key.c_str()) + " (" + plugins_.back()->info().id + ")", core::Tone::Error);
}

std::vector<PluginInfo> App::plugins() const {
  std::vector<PluginInfo> out;
  for (const auto& p : plugins_) out.push_back(p->info());
  return out;
}

void App::open_targets() {
  const auto rows = robots_.rows();
  if (rows.empty()) {
    ui_.toast(tr("srf-viz.app.no_app_connected"), core::Tone::Info);
    return;
  }
  std::vector<std::string> options;
  std::vector<bool> checked;
  for (const auto& row : rows) {
    options.push_back(std::string(row.reference ? "★ " : "  ") + (row.live ? "● " : "○ ") + row.label);
    checked.push_back(row.targeted);
  }
  ui_.choose_many(tr("srf-viz.app.targets_receive_the_commands_reference"), std::move(options), std::move(checked),
                  [this, rows](std::optional<std::vector<std::size_t>> picked) {
                    if (!picked || picked->empty()) return;  // 대상은 1 개 이상
                    for (std::size_t i : *picked) robots_.set_targeted(rows[i].name, true);
                    for (std::size_t i = 0; i < rows.size(); ++i) {
                      if (std::find(picked->begin(), picked->end(), i) == picked->end()) robots_.set_targeted(rows[i].name, false);
                    }
                  });
}

void App::tick() {
  robots_.refresh();
  dispatcher_.drain();
  window_.tick();
}

}  // namespace srf_viz::tui
