#include "apps_view.hpp"

#include <algorithm>
#include <cstdio>
#include <set>

#include "srf_engine/context.hpp"
#include "srf_engine/net/net_peer.hpp"
#include "srf_engine/util/json.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz {

namespace {

AppLink parse_link(const srf_engine::Json& link) {
  AppLink out;
  out.app = link["app"].as_string();
  out.id = link["id"].as_string();
  out.endpoint = link["endpoint"].as_string();
  out.dir = link["dir"].as_string();
  out.rtt_ms = link["rtt_ms"].as_double(-1.0);
  out.tx_rate = link["tx_rate"].as_double();
  out.rx_rate = link["rx_rate"].as_double();
  out.tx_bytes = link["tx_bytes"].as_double();
  out.rx_bytes = link["rx_bytes"].as_double();
  out.queued = link["queued"].as_int();
  out.queued_bytes = link["queued_bytes"].as_double();
  out.dropped = link["dropped"].as_int();
  return out;
}

std::vector<std::string> strings(const srf_engine::Json& array) {
  std::vector<std::string> out;
  if (array.is_array())
    for (const auto& item : array.as_array()) out.push_back(item.as_string());
  return out;
}

}  // namespace

AppsView::AppsView(srf_engine::Node& node) : node_(node) {
  subscription_ = node.subscribe<srf_engine::msgs::String>("srf/apps", [this](const srf_engine::msgs::String& message) {
    const auto json = srf_engine::Json::parse(message.data);
    if (!json || !(*json)["id"].is_string()) return;
    const std::string id = (*json)["id"].as_string();
    std::lock_guard<std::mutex> lock(mutex_);
    apps_[id] = Heard{message.data, Clock::now()};
    for (const auto& link : (*json)["links"].as_array()) {
      if (link["dir"].as_string() != "out") continue;  // 연결마다 붙인 쪽 기록 하나만
      auto& list = history_[id + "|" + link["id"].as_string()];
      list.push_back({link["rtt_ms"].as_double(-1.0), link["tx_rate"].as_double() + link["rx_rate"].as_double(), link["dropped"].as_int()});
      while (list.size() > kHistory) list.pop_front();
    }
  });
}

std::vector<AppCard> AppsView::snapshot(Clock::time_point now) {
  const auto clocks = core::AppClock::known(node_.context());
  std::vector<AppCard> cards;
  std::lock_guard<std::mutex> lock(mutex_);
  for (auto it = apps_.begin(); it != apps_.end();) {
    const double age = std::chrono::duration<double>(now - it->second.at).count();
    if (age > kForgetSec) {
      it = apps_.erase(it);
      continue;
    }
    const auto json = srf_engine::Json::parse(it->second.json);
    ++it;
    if (!json) continue;
    AppCard card;
    card.app = (*json)["app"].as_string();
    card.id = (*json)["id"].as_string();
    card.protocol = static_cast<int>((*json)["protocol"].as_int());
    card.listen = static_cast<int>((*json)["listen"].as_int());
    card.authenticated = (*json)["authenticated"].as_bool();
    card.relay = core::relay_text(*json);
    card.servers = core::servers_text(*json);
    card.clock = core::AppClock::find(node_.context(), clocks, card.id);
    card.age_sec = age;
    card.stale = age > kStaleSec;
    card.fade = card.stale ? std::max(0.25, 1.0 - (age - kStaleSec) / (kForgetSec - kStaleSec) * 0.75) : 1.0;
    for (const auto& link : (*json)["links"].as_array()) {
      AppLink out = parse_link(link);
      const auto found = history_.find(out.dir == "out" ? card.id + "|" + out.id : out.id + "|" + card.id);
      if (found != history_.end() && !found->second.empty()) {
        for (const auto& sample : found->second) {
          out.rtt_history.push_back(sample.rtt);
          out.rate_history.push_back(sample.rate);
        }
        out.dropping = found->second.back().dropped > found->second.front().dropped;
      }
      card.links.push_back(std::move(out));
    }
    cards.push_back(std::move(card));
  }
  // 다시 켠 App: 같은 이름이 새 id 로 들리면 멈춘 옛 id 는 바로 잊는다 (core::AppsModel 과 같은 규칙 — 흐린 옛 줄이 안 남게)
  std::set<std::string> live;
  for (const auto& card : cards) {
    if (!card.stale) live.insert(card.app);
  }
  cards.erase(std::remove_if(cards.begin(), cards.end(), [&](const AppCard& card) {
                if (!card.stale || live.count(card.app) == 0) return false;
                apps_.erase(card.id);
                return true;
              }),
              cards.end());
  std::sort(cards.begin(), cards.end(), [](const AppCard& a, const AppCard& b) {
    return app_label(a.app, a.id) < app_label(b.app, b.id);
  });
  return cards;
}

AppDetail AppsView::detail(const std::string& id) {
  std::vector<std::string> ids;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& [app_id, heard] : apps_) ids.push_back(app_id);
  }
  struct Got {
    std::string label;
    std::vector<std::string> publishes, subscribes, services;
  };
  std::map<std::string, Got> got;
  AppDetail detail;
  for (const auto& app_id : ids) {
    if (app_id.size() != 16 || app_id.find_first_not_of("0123456789abcdef") != std::string::npos) continue;
    try {
      const auto reply = node_.context().services().call<srf_engine::msgs::Empty, srf_engine::msgs::String>(
          "srf/apps/" + app_id, srf_engine::msgs::Empty{}, srf_engine::net::app_id(std::stoull(app_id, nullptr, 16)));
      const auto json = srf_engine::Json::parse(reply.data);
      if (!json) continue;
      got[app_id] = Got{app_label((*json)["app"].as_string(), app_id), strings((*json)["publishes"]),
                        strings((*json)["subscribes"]), strings((*json)["services"])};
    } catch (const std::exception& error) {
      if (app_id == id) detail.error = srf_viz::i18n::local_message(error);
    }
  }
  const auto mine = got.find(id);
  if (mine == got.end()) {
    if (detail.error.empty()) detail.error = tr("srf-viz.common.no_answer_disconnected");
    return detail;
  }
  detail.publishes = mine->second.publishes;
  detail.subscribes = mine->second.subscribes;
  detail.services = mine->second.services;
  static const std::set<std::string> kShared = {"rosout", "diagnostics", "parameter_events", "srf/apps"};  // 원래 App 마다 낸다
  for (const auto& [other_id, other] : got) {
    if (other_id == id) continue;
    for (const auto& topic : detail.publishes)
      if (!kShared.count(topic) && std::count(other.publishes.begin(), other.publishes.end(), topic))
        detail.shared_topics[topic].push_back(other.label);
    for (const auto& service : detail.services)
      if (std::count(other.services.begin(), other.services.end(), service)) detail.shared_services[service].push_back(other.label);
  }
  return detail;
}

std::string human_bytes(double bytes) {
  const char* units[] = {"B", "K", "M", "G"};
  int unit = 0;
  while (bytes >= 1024.0 && unit < 3) bytes /= 1024.0, ++unit;
  char text[32];
  std::snprintf(text, sizeof(text), unit == 0 ? "%.0f%s" : "%.1f%s", bytes, units[unit]);
  return text;
}

std::string rtt_text(double rtt_ms) {
  if (rtt_ms < 0.0) return "rtt -";
  char text[32];
  std::snprintf(text, sizeof(text), rtt_ms < 10.0 ? "%.1fms" : "%.0fms", rtt_ms);
  return text;
}

std::string spark(const std::vector<double>& values) {
  static const char* kBars[] = {"▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"};
  double max = 0.0;
  for (const double value : values) max = std::max(max, value);
  std::string out;
  for (const double value : values) {
    if (value < 0.0) continue;
    const int level = max <= 0.0 ? 0 : std::min(7, static_cast<int>(value / max * 7.0 + 0.5));
    out += kBars[level];
  }
  return out;
}


std::vector<srf_engine::net::DiscoveredPeer> AppsView::discover_missing(const std::string& self) {
  const auto found = srf_engine::net::discover(1.5);
  std::set<std::string> heard;
  for (const auto& card : snapshot()) {
    if (!card.stale) heard.insert(card.app);
  }
  std::vector<srf_engine::net::DiscoveredPeer> out;
  for (const auto& peer : found) {
    if (peer.name != self && heard.count(peer.name) == 0) out.push_back(peer);
  }
  return out;
}

}  // namespace srf_viz
