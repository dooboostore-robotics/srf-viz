#include "features/apps/tui/app_item.hpp"

#include "srf_viz/core/models/apps/apps_format.hpp"
#include "srf_viz/core/params.hpp"
#include "srf_viz/core/presentation/ui_port.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/tui/window.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::features {

using core::AppsFormat;

namespace {
constexpr double kSlowRttMs = 100.0;
}

std::string app_row(const core::AppCard& card, bool target) {
  return std::string(card.stale ? "○ " : "● ") + card.label() + " · " + AppsFormat::age(card.age_sec) + (card.clock.off ? " · " + card.clock.text : "") + (target ? std::string(" ◀ ") + tr("target") : std::string());
}

void open_app(const core::AppCard& card, core::Robots& robots, tui::Window& window, core::UiPort& ui) {
  const auto detail = [&window, id = card.id, label = card.label()] {
    window.navigate("apps.detail", core::Params().set("id", id).set("label", label));
  };
  ui.select(card.label(), {tr("★ Make reference (also a target)"), tr("Show on the map (★ reference + map)"), tr("Topics and services (details)")},
            [&robots, &window, &ui, detail, name = card.app, label = card.label()](std::optional<std::size_t> picked) {
              if (!picked) return;
              if (*picked == 2) return detail();
              robots.set_focus(name);
              ui.toast(i18n::text("★ Reference: %s", label.c_str()));
              if (*picked == 1) {
                window.home();
                window.navigate("map");
              }
            });
}

ftxui::Element AppItem::render(const tui::RenderContext& context) {
  ftxui::Element e = MenuItem::render(context);
  return card_.stale && !context.selected ? e | ftxui::dim : e;
}

tui::Lines AppItem::card_lines() const {
  const auto& c = card_;
  std::string meta = c.listen > 0 ? i18n::text("listens on :%d", c.listen) : std::string(tr("does not listen"));
  if (!c.servers.empty()) {
    std::string servers;
    for (const auto& s : c.servers) servers += (servers.empty() ? "" : ", ") + s;
    meta += " · " + i18n::text("connects to %s", servers.c_str());
  }
  meta += c.authenticated ? std::string(" · ") + tr("checks keys") : std::string(" · ") + tr("open to anyone");
  meta += " · v" + std::to_string(c.protocol);
  meta += " · " + c.relay;
  tui::Lines lines = {{c.label() + (target_ ? std::string("  ◀ ") + tr("target") : std::string()), core::Tone::Accent, true},
                      {meta},
                      {i18n::text("last heard %s", AppsFormat::age(c.age_sec).c_str()) + (c.stale ? std::string(" · ") + tr("silent") : std::string()), c.stale ? core::Tone::Error : core::Tone::Dim},
                      {c.clock.text + (c.clock.off ? std::string(" · ") + tr(core::AppClock::kOffReason) : ""), c.clock.off ? core::Tone::Error : core::Tone::Dim},
                      {""},
                      {i18n::text("Connections (%zu)", c.links.size()), core::Tone::Normal, true}};
  if (c.links.empty()) lines.push_back({std::string("  ") + tr("no connections"), core::Tone::Dim});
  for (const auto& l : c.links) {
    // 연결마다: 왕복 지연의 물결 · 오간 양의 물결 (최근 1 분) · 숫자
    const auto tone = [&c](bool bad) { return c.stale ? core::Tone::Dim : bad ? core::Tone::Error : core::Tone::Normal; };
    lines.push_back({.text = std::string(l.dir == "out" ? "  → " : "  ← ") + core::app_label(l.app, l.id),
                     .tone = tone(l.rtt_ms >= kSlowRttMs),
                     .figure = core::Wave{l.rtt_history},
                     .value = AppsFormat::rtt(l.rtt_ms),
                     .note = tr("round trip")});
    core::graph_lines(lines, l.rtt_history, tone(l.rtt_ms >= kSlowRttMs));
    lines.push_back({.tone = tone(l.dropping),
                     .figure = core::Wave{l.rate_history},
                     .value = AppsFormat::bytes(l.tx_rate + l.rx_rate) + "/s",
                     .note = tr("both ways")});
    lines.push_back({"    ↑" + AppsFormat::bytes(l.tx_rate) + "/s ↓" + AppsFormat::bytes(l.rx_rate) + "/s · " +
                         i18n::text("queue %lld (%s) · dropped %lld", static_cast<long long>(l.queued), AppsFormat::bytes(l.queued_bytes).c_str(), static_cast<long long>(l.dropped)),
                     l.dropping ? core::Tone::Error : core::Tone::Dim});
  }
  lines.push_back({""});
  lines.push_back({tr("Enter: make reference ★, show on the map, topics and services (!: also in another app)"), core::Tone::Dim});
  return lines;
}

}  // namespace srf_viz::features
