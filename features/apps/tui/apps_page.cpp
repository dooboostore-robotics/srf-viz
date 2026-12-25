#include "features/apps/tui/apps_page.hpp"

#include <set>

#include "features/apps/tui/app_item.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/tui/menus/action_item.hpp"
#include "srf_viz/tui/menus/info_item.hpp"
#include "srf_viz/core/i18n.hpp"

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
    add<tui::ActionItem>("f", [this] { return std::string(finding_ ? tr("Searching…") : tr("Find apps (on the network, not connected here)")); }, [this] { find(); },
                         [this] { return !finding_; });
  };
  if (cards.empty()) {
    add<tui::InfoItem>(tr("Nothing on srf/apps yet"));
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
      found_.push_back(std::string(tr("Find apps")) + ": " + result.error());
      return;
    }
    std::set<std::string> heard;
    for (const auto& card : model_.cards()) {
      if (!card.stale) heard.insert(card.app);
    }
    for (const auto& peer : result.value()) {
      if (heard.count(peer.name) != 0) continue;
      found_.push_back("○ " + peer.name + ": " + i18n::text("found at %s:%d, not connected to this viz", peer.host.c_str(), static_cast<int>(peer.port)) +
                       (peer.auth ? std::string(" · ") + tr("only listed apps") : std::string()));
    }
    if (found_.empty()) found_.push_back(i18n::text("Found on the network: %zu, all connected", result.value().size()));
    dirty_ = true;
  });
}

tui::Lines AppsPage::center_lines() {
  tui::Lines lines;
  if (count_ == 0) {
    lines.push_back({.text = tr("Nothing on srf/apps yet (it comes every 2 s)"), .figure = core::Flow{}});
    return lines;
  }
  const std::string targets = robots_.targets_text();
  lines.push_back({i18n::text("Apps: %s · targets: %s", std::to_string(count_).c_str(), targets.empty() ? tr("all") : targets.c_str()) + " · " + i18n::text("silent: %s", std::to_string(stale_).c_str()) + " · " +
                       i18n::text("silent after %s s, gone after %s s", "5", "60"),
                   stale_ > 0 ? core::Tone::Warn : core::Tone::Normal});
  if (finding_) lines.push_back({.text = tr("Searching the network for apps"), .figure = core::Flow{}});
  for (const auto& line : found_) lines.push_back({line, core::Tone::Warn});
  lines.push_back({""});
  if (const auto* item = dynamic_cast<const AppItem*>(menu().focused())) {
    for (auto& line : item->card_lines()) lines.push_back(std::move(line));
  }
  return lines;
}

}  // namespace srf_viz::features
