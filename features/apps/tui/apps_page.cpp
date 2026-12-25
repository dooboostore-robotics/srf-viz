#include "features/apps/tui/apps_page.hpp"

#include <set>

#include "features/apps/tui/app_item.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/tui/menus/action_item.hpp"
#include "srf_viz/tui/menus/info_item.hpp"

namespace srf_viz::features {

AppsPage::AppsPage(core::AppsModel& model, core::Robots& robots, tui::Window& window, core::UiPort& ui)
    : Menu("Apps", Place::Main), model_(model), robots_(robots), window_(window), ui_(ui), changed_(model.changed.connect([this] { dirty_ = true; })),
      robots_changed_(robots.changed.connect([this] { dirty_ = true; })) {
  rebuild();
}

void AppsPage::tick() {
  if (dirty_ || Clock::now() - built_at_ >= kRefresh) rebuild();
}

std::string AppsPage::focused_id() {
  const auto* item = dynamic_cast<const AppItem*>(menu().focused());
  return item == nullptr ? std::string() : item->card().id;
}

void AppsPage::rebuild() {
  const std::string keep = focused_id();
  dirty_ = false;
  built_at_ = Clock::now();
  const auto cards = model_.cards(built_at_);
  count_ = cards.size();
  stale_ = 0;
  clear_items();
  // 맨 끝 줄 (App 번호 차례를 흔들지 않게): 로봇 찾기
  const auto add_find = [this] {
    add<tui::ActionItem>("f", [this] { return std::string(finding_ ? "찾는 중…" : "App 찾기 (네트워크 비콘 — 안 붙은 App)"); }, [this] { find(); },
                         [this] { return !finding_; });
  };
  if (cards.empty()) {
    add<tui::InfoItem>("srf/apps 를 아직 못 들었다");
    add_find();
    return;
  }
  for (std::size_t i = 0; i < cards.size(); ++i) {
    if (cards[i].stale) ++stale_;
    add<AppItem>(std::to_string(i + 1), cards[i], robots_.targeted(cards[i].app), robots_, window_, ui_);
    if (cards[i].id == keep) menu().focus_index(i);
  }
  add_find();
}

void AppsPage::find() {
  if (finding_) return;
  finding_ = true;
  model_.discover().then(lifetime_.guard(), [this](const core::Result<std::vector<srf_engine::net::DiscoveredPeer>>& result) {
    finding_ = false;
    found_.clear();
    if (!result) {
      found_.push_back("App 찾기: " + result.error());
      return;
    }
    std::set<std::string> heard;
    for (const auto& card : model_.cards()) {
      if (!card.stale) heard.insert(card.app);
    }
    for (const auto& peer : result.value()) {
      if (heard.count(peer.name) != 0) continue;
      found_.push_back("○ " + peer.name + " — 찾음 " + peer.host + ":" + std::to_string(peer.port) + " · 이 viz 에 안 붙었다 (붙는 곳" +
                       (peer.auth ? " · 목록의 App 만 받는다" : "") + ")");
    }
    if (found_.empty()) found_.push_back("네트워크에서 찾은 " + std::to_string(result.value().size()) + "개 모두 붙어 있다");
    dirty_ = true;
  });
}

tui::Lines AppsPage::center_lines() {
  tui::Lines lines;
  if (count_ == 0) {
    lines.push_back({.text = "srf/apps 를 아직 못 들었다 (2 초마다 온다)", .figure = core::Flow{}});
    return lines;
  }
  const std::string targets = robots_.targets_text();
  lines.push_back({"App " + std::to_string(count_) + "개 · 대상 " + (targets.empty() ? std::string("모두") : targets) + " · 안 들림 " + std::to_string(stale_) +
                       " · 2 초마다 srf/apps · 5 초 안 들리면 멈춤 · 60 초에 사라짐",
                   stale_ > 0 ? core::Tone::Warn : core::Tone::Normal});
  if (finding_) lines.push_back({.text = "네트워크에서 App 찾는 중", .figure = core::Flow{}});
  for (const auto& line : found_) lines.push_back({line, core::Tone::Warn});
  lines.push_back({""});
  if (const auto* item = dynamic_cast<const AppItem*>(menu().focused())) {
    for (auto& line : item->card_lines()) lines.push_back(std::move(line));
  }
  return lines;
}

}  // namespace srf_viz::features
