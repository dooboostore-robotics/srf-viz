#include "tui/plugins/apps/apps_page.hpp"

#include <set>

#include "tui/plugins/apps/app_item.hpp"
#include "srf_viz/core/presentation/ui_port.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/tui/menus/action_item.hpp"
#include "srf_viz/tui/menus/info_item.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::features {

AppsPage::AppsPage(core::AppsModel& model, core::Robots& apps, tui::Window& window, core::UiPort& ui)
    : Menu("Apps", Place::Main), model_(model), apps_(apps), window_(window), ui_(ui), changed_(model.changed.connect([this] { dirty_ = true; })),
      apps_changed_(apps.changed.connect([this] { dirty_ = true; })) {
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
    add<tui::ActionItem>("a", i18n::tr_later("srf-viz.app_servers.ask_an_app_to_connect_here"), [this] { ask(); }, [this] { return !asking_; });
  };
  if (cards.empty()) {
    add<tui::InfoItem>(i18n::tr_later("srf-viz.common.nothing_on_srf_apps_yet"));
    add_find();
    return;
  }
  for (std::size_t i = 0; i < cards.size(); ++i) {
    if (cards[i].stale) ++stale_;
    add<AppItem>(std::to_string(i + 1), cards[i], apps_.targeted(cards[i].app), apps_, window_, ui_);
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

void AppsPage::ask() {
  if (asking_) return;
  asking_ = true;
  ui_.toast(tr("srf-viz.app_servers.looking"));
  model_.find_to_ask().then(lifetime_.guard(), [this](const core::Result<std::vector<core::ConnectToMe::Target>>& result) {
    asking_ = false;
    if (!result) return ui_.toast(result.error(), core::Tone::Error);
    std::vector<std::string> names;
    for (const auto& app : result.value()) names.push_back(std::string(app.attached ? "● " : "○ ") + app.name + (app.name == app.address ? "" : "  " + app.address));
    names.push_back(tr("srf-viz.app_servers.type_an_address"));
    ui_.select(tr("srf-viz.app_servers.which_app_is_asked"), std::move(names), [this, apps = result.value()](std::optional<std::size_t> picked) {
      if (!picked) return;
      if (*picked >= apps.size()) return ask_typed({}, {});
      const auto& app = apps[*picked];
      if (!app.attached && model_.connect_to_me().needs_key()) return ask_typed(app.name, app.address);
      srf_engine::net::PeerServer server(app.address);
      server.name = app.name;
      ask(std::move(server));
    });
  });
}

void AppsPage::ask_typed(const std::string& name, const std::string& address) {
  core::FormSpec spec;
  spec.title = tr("srf-viz.app_servers.ask_an_app_to_connect_here");
  spec.submit = tr("srf-viz.app_servers.connect_to_me");
  spec.fields = {{.key = "address", .label = tr("srf-viz.app_servers.address"), .value = address, .validate = core::not_empty(tr("srf-viz.app_servers.address")), .hint = "192.168.0.20:9000"}};
  if (model_.connect_to_me().needs_key()) spec.fields.push_back({.key = "public_key", .label = tr("srf-viz.app_servers.its_public_key"), .validate = core::not_empty(tr("srf-viz.app_servers.its_public_key"))});
  ui_.form(std::move(spec), [this, name](std::optional<core::FormValues> values) {
    if (!values) return;
    std::string where = values->at("address");
    if (where.find(':') == std::string::npos) where += ":9000";
    const auto key = values->find("public_key");
    srf_engine::net::PeerServer server(where, key == values->end() ? std::string() : key->second);
    server.name = name;
    ask(std::move(server));
  });
}

void AppsPage::ask(srf_engine::net::PeerServer app) {
  const std::string name = app.name.empty() ? app.address : app.name;
  asking_ = true;
  ui_.toast(i18n::text("srf-viz.app_servers.asking", name.c_str()));
  model_.ask_to_connect(std::move(app)).then(lifetime_.guard(), [this, name](const core::Result<std::string>& result) {
    asking_ = false;
    if (result) ui_.toast(i18n::text("srf-viz.app_servers.it_came", name.c_str(), result.value().c_str()), core::Tone::Good);
    else ui_.toast(i18n::text("srf-viz.app_servers.failed", name.c_str(), result.error().c_str()), core::Tone::Error);
  });
}

tui::Lines AppsPage::center_lines() {
  tui::Lines lines;
  if (count_ == 0) {
    lines.push_back({.text = tr("srf-viz.apps.nothing_on_srf_apps_yet"), .figure = core::Flow{}});
    return lines;
  }
  const std::string targets = apps_.targets_text();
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
