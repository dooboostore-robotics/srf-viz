#include "srf_viz/core/models/apps/app_card.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

std::string relay_text(const srf_engine::Json& intro) {
  if (!intro["relay"].as_bool(true)) return tr("srf-viz.common.no_relay");
  std::string out;
  if (intro["relay_filter"].is_array())
    for (const auto& app : intro["relay_filter"].as_array()) out += (out.empty() ? "" : ", ") + app.as_string();
  return i18n::text("srf-viz.common.relays", out.empty() ? tr("srf-viz.common.all") : out.c_str());
}

std::optional<AppCard> AppCard::parse(std::string_view text) {
  const auto json = srf_engine::Json::parse(text);
  if (!json || !(*json)["id"].is_string()) return std::nullopt;
  const auto& j = *json;
  AppCard card;
  card.app = j["app"].as_string();
  card.id = j["id"].as_string();
  card.protocol = static_cast<int>(j["protocol"].as_int());
  card.listen = static_cast<int>(j["listen"].as_int());
  card.authenticated = j["authenticated"].as_bool();
  card.receives = j["receives"].as_int(1) > 0;
  card.relay = relay_text(j);
  if (j["servers"].is_array()) {
    for (const auto& s : j["servers"].as_array()) card.servers.push_back(s.as_string());
  }
  if (j["links"].is_array()) {
    for (const auto& l : j["links"].as_array()) {
      AppLink link;
      link.app = l["app"].as_string();
      link.id = l["id"].as_string();
      link.endpoint = l["endpoint"].as_string();
      link.dir = l["dir"].as_string();
      link.rtt_ms = l["rtt_ms"].as_double(-1.0);
      link.tx_rate = l["tx_rate"].as_double();
      link.rx_rate = l["rx_rate"].as_double();
      link.tx_bytes = l["tx_bytes"].as_double();
      link.rx_bytes = l["rx_bytes"].as_double();
      link.queued = l["queued"].as_int();
      link.queued_bytes = l["queued_bytes"].as_double();
      link.dropped = l["dropped"].as_int();
      card.links.push_back(std::move(link));
    }
  }
  return card;
}

}  // namespace srf_viz::core
