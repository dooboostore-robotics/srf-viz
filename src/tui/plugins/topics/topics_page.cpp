#include "tui/plugins/topics/topics_page.hpp"

#include <cstdio>
#include <string>

#include "srf_viz/core/worker.hpp"
#include "srf_viz/core/models/topics/pretty_json.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/core/store.hpp"
#include "srf_viz/tui/menus/action_item.hpp"
#include "srf_viz/tui/menus/info_item.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::features {

namespace {
constexpr std::size_t kJsonLines = 400;
constexpr double kFreshSec = 2.0;

std::string human_bytes(std::size_t bytes) {
  char text[32];
  if (bytes >= 1'000'000) std::snprintf(text, sizeof(text), "%.1f MB", static_cast<double>(bytes) / 1e6);
  else if (bytes >= 1'000) std::snprintf(text, sizeof(text), "%.1f KB", static_cast<double>(bytes) / 1e3);
  else std::snprintf(text, sizeof(text), "%zu B", bytes);
  return text;
}

std::string hz_text(double hz) {
  char text[32];
  std::snprintf(text, sizeof(text), "%.1f Hz", hz);
  return text;
}
}  // namespace

TopicsPage::TopicsPage(core::Store& store, core::Worker& worker, core::Robots& apps, std::shared_ptr<core::TopicsModel> model, std::string watch)
    : Menu(i18n::tr_later("srf-viz.common.topics"), Place::Main),
      store_(store),
      worker_(worker),
      model_(std::move(model)),
      apps_(apps),
      pending_watch_(std::move(watch)),
      catalog_changed_(model_->catalog().changed.connect([this] { dirty_ = true; })) {
  rebuild();
}

TopicsPage::~TopicsPage() { model_->unwatch(); }

void TopicsPage::tick() {
  model_->tick();
  // 왼쪽 Topics 에서 고른 토픽 (목록에 들어온 뒤에). 만들 때가 아니라 여기서 — 닫히는 앞 토픽 화면이 고른 것을 놓은 다음이다
  if (!pending_watch_.empty() && model_->catalog().find(pending_watch_) != nullptr) {
    model_->watch(pending_watch_);
    pending_watch_.clear();
    dirty_ = true;
  }
  if (dirty_) rebuild();
  ask();
}

void TopicsPage::ask() {
  const std::string topic = model_->watching();
  const auto now = std::chrono::steady_clock::now();
  if (topic.empty() || asking_ || (topic == asked_ && now - asked_at_ < core::TopicDetail::kRefresh)) return;
  if (topic != asked_) endpoints_.reset();
  asked_ = topic;
  asking_ = true;
  worker_.run(store_.dispatcher(), [&context = store_.context(), topic] { return core::TopicDetail::ask(context, topic); }).then(lifetime_.guard(), [this](const core::Result<core::TopicDetail>& result) {
    asking_ = false;
    asked_at_ = std::chrono::steady_clock::now();
    if (result && result.value().topic == asked_) endpoints_ = result.value();
  });
}

void TopicsPage::add_endpoints(tui::Lines& lines) const {
  if (!endpoints_) {
    lines.push_back({.text = tr("srf-viz.common.asking_for_publishers_and_subscribers"), .figure = core::Flow{}});
    return;
  }
  const auto add = [&lines](const std::string& title, const std::vector<core::TopicDetail::Endpoint>& endpoints) {
    lines.push_back({title + " (" + std::to_string(endpoints.size()) + ") app · node · class", core::Tone::Normal, true});
    for (const auto& endpoint : endpoints) {
      lines.push_back({"  " + endpoint.app + " · " + endpoint.node + " · " + endpoint.node_class});
      lines.push_back({"    " + endpoint.qos, core::Tone::Dim});
      if (!endpoint.stats.empty()) lines.push_back({"    " + endpoint.stats, endpoint.attention ? core::Tone::Warn : core::Tone::Dim});
    }
  };
  add(tr("srf-viz.common.publishers"), endpoints_->publishers);
  add(tr("srf-viz.common.subscribers"), endpoints_->subscriptions);
  for (const auto& app : endpoints_->unknown) lines.push_back({i18n::text("srf-viz.common.no_answer_from_its_publishers", app.c_str()), core::Tone::Warn});
}

void TopicsPage::rebuild() {
  dirty_ = false;
  clear_items();
  const auto& entries = model_->catalog().entries();
  if (entries.empty()) {
    add<tui::InfoItem>(i18n::tr_later("srf-viz.common.no_topics"));
    return;
  }
  const std::string watching = model_->watching();
  const bool several = entries.front().app != entries.back().app;
  for (std::size_t i = 0; i < entries.size(); ++i) {
    const std::string name = entries[i].name, from = several ? " · " + apps_.label(entries[i].app) : "";
    add<tui::ActionItem>(std::to_string(i + 1), [this, name, from] { return name + from + (model_->watching() == name ? " ●" : ""); },
                         [this, name] { model_->watch(name); });
    if (name == watching) menu().focus_index(i);  // 목록이 바뀌어도 고른 줄에 머문다
  }
}

tui::Lines TopicsPage::center_lines() {
  const core::TopicProbe* probe = model_->probe();
  return probe == nullptr ? overview() : detail(*probe);
}

tui::Lines TopicsPage::overview() const {
  const auto& entries = model_->catalog().entries();
  if (entries.empty()) return {{tr("srf-viz.topics.no_topics_check_the_connection"), core::Tone::Dim}};
  tui::Lines lines = {{i18n::text("srf-viz.topics.topics_choose_one_by_number", entries.size()), core::Tone::Accent, true},
                      {""}};
  std::string app;
  for (const auto& entry : entries) {
    if (entry.app != app) lines.push_back({apps_.label(app = entry.app), core::Tone::Normal, true});
    const auto* stats = model_->catalog().stats(entry.name);
    const std::string type = entry.type.empty() ? "?" : entry.type;
    const std::string note = (entry.remote ? std::string(std::string("· ") + tr("srf-viz.topics.remote") + " ") : std::string()) + (stats ? "· " + srf_engine::to_string(*stats) : "");
    tui::Line line{.text = std::string(model_->subscribed(entry.name) ? "● " : "○ ") + entry.name, .tone = core::Tone::Dim, .value = type, .note = note};
    if (const auto& trail = model_->trail(entry.name, entry.app); !trail.empty()) {  // 받는 토픽만 밝게
      line.tone = core::Tone::Normal;
      line.figure = core::Wave{trail};
      line.value = hz_text(trail.back());
      line.note = type + (note.empty() ? "" : " " + note);
    }
    if (stats && stats->attention()) line.tone = core::Tone::Warn;
    lines.push_back(std::move(line));
  }
  return lines;
}

tui::Lines TopicsPage::detail(const core::TopicProbe& probe) const {
  tui::Lines lines = {{probe.name(), core::Tone::Accent, true}, {probe.type().empty() ? tr("srf-viz.topics.type_unknown") : probe.type(), core::Tone::Dim}, {""}};
  if (!probe.error().empty()) {
    lines.push_back({std::string(tr("srf-viz.common.subscribing_failed")) + ": " + probe.error(), core::Tone::Error});
    return lines;
  }
  if (!probe.decodable()) {
    lines.push_back({tr("srf-viz.topics.no_codec_for_this_type"), core::Tone::Warn});
    return lines;
  }
  add_endpoints(lines);
  lines.push_back({""});
  const auto apps = probe.robots();
  if (apps.empty()) {
    lines.push_back({.text = tr("srf-viz.topics.waiting_for_a_message"), .figure = core::Flow{}});
    return lines;
  }
  const auto shown = probe.shown_app();
  for (const auto& app : apps) {
    const auto sample = probe.sample_from(app);
    if (!sample) continue;
    const bool fresh = sample->age && *sample->age < kFreshSec;
    const auto& trail = model_->trail(probe.name(), app);
    lines.push_back({.text = std::string(shown == app ? "● " : "○ ") + apps_.label(app),
                     .tone = fresh ? core::Tone::Normal : core::Tone::Dim,
                     .bold = shown == app,
                     .figure = core::Wave{trail},
                     .value = hz_text(trail.empty() ? sample->hz : trail.back()),
                     .note = human_bytes(sample->bytes) + " · " + i18n::text("srf-viz.topics.messages", static_cast<unsigned long long>(sample->count))});
    if (shown == app) core::graph_lines(lines, trail, fresh ? core::Tone::Good : core::Tone::Dim);
  }
  lines.push_back({""});
  if (!probe.has_json()) {
    lines.push_back({tr("srf-viz.topics.no_json_for_this_type"), core::Tone::Dim});
    return lines;
  }
  if (!shown) {
    lines.push_back({i18n::text("srf-viz.topics.nothing_on_this_topic_yet", apps_.label(apps_.focus()).c_str()), core::Tone::Warn});
    return lines;
  }
  const auto sample = probe.sample_from(*shown);
  lines.push_back({"― " + i18n::text("srf-viz.topics.last_message_from", apps_.label(*shown).c_str()) + " ―", core::Tone::Dim});
  for (auto& row : core::PrettyJson::lines(sample ? sample->json : std::string(), kJsonLines)) lines.push_back({std::move(row)});
  return lines;
}

}  // namespace srf_viz::features
