#include "srf_viz/core/models/apps/app_card.hpp"
#include "srf_engine/net/net_peer.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

std::string relay_text(const srf_engine::Json& intro) {
  if (!intro["relay"]["enabled"].as_bool(true)) return tr("srf-viz.common.no_relay");
  const std::string filter = srf_engine::net::relay_filter_text(intro["relay"]);
  return i18n::text("srf-viz.common.relays", filter.empty() ? tr("srf-viz.common.all") : filter.c_str());
}

std::vector<std::string> servers_text(const srf_engine::Json& intro) {
  std::vector<std::string> out;
  for (const auto& server : intro["servers"].as_array())
    if (server["connect"].as_bool()) out.push_back(srf_engine::net::server_text(server));
  return out;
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
  card.servers = servers_text(j);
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
