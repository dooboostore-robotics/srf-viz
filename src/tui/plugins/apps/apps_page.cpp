#include "tui/plugins/apps/apps_page.hpp"

#include <set>

#include "tui/plugins/apps/app_item.hpp"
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
    add<tui::ActionItem>("f", [this] { return std::string(finding_ ? tr("srf-viz.apps.searching") : tr("srf-viz.apps.find_apps_on_the_network")); }, [this] { find(); },
                         [this] { return !finding_; });
  };
  if (cards.empty()) {
    add<tui::InfoItem>(i18n::tr_later("srf-viz.common.nothing_on_srf_apps_yet"));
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
      found_.push_back(std::string(tr("srf-viz.apps.find_apps")) + ": " + result.error());
      return;
    }
    std::set<std::string> heard;
    for (const auto& card : model_.cards()) {
      if (!card.stale) heard.insert(card.app);
    }
    for (const auto& peer : result.value()) {
      if (heard.count(peer.name) != 0) continue;
      found_.push_back("○ " + peer.name + ": " + i18n::text("srf-viz.apps.found_at_not_connected_to", peer.host.c_str(), static_cast<int>(peer.port)) +
                       (peer.auth ? std::string(" · ") + tr("srf-viz.apps.only_listed_apps") : std::string()));
    }
    if (found_.empty()) found_.push_back(i18n::text("srf-viz.apps.found_on_the_network_all", result.value().size()));
    dirty_ = true;
  });
}

tui::Lines AppsPage::center_lines() {
  tui::Lines lines;
  if (count_ == 0) {
    lines.push_back({.text = tr("srf-viz.apps.nothing_on_srf_apps_yet"), .figure = core::Flow{}});
    return lines;
  }
  const std::string targets = robots_.targets_text();
  lines.push_back({i18n::text("srf-viz.apps.apps_targets", std::to_string(count_).c_str(), targets.empty() ? tr("srf-viz.common.all") : targets.c_str()) + " · " + i18n::text("srf-viz.apps.silent", std::to_string(stale_).c_str()) + " · " +
                       i18n::text("srf-viz.apps.silent_after_s_gone_after", "5", "60"),
                   stale_ > 0 ? core::Tone::Warn : core::Tone::Normal});
  if (finding_) lines.push_back({.text = tr("srf-viz.apps.searching_the_network_for_apps"), .figure = core::Flow{}});
  for (const auto& line : found_) lines.push_back({line, core::Tone::Warn});
  lines.push_back({""});
  if (const auto* item = dynamic_cast<const AppItem*>(menu().focused())) {
    for (auto& line : item->card_lines()) lines.push_back(std::move(line));
  }
  return lines;
}

}  // namespace srf_viz::features
