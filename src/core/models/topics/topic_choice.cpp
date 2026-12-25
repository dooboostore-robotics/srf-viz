#include "srf_viz/core/models/topics/topic_choice.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <set>
#include <stdexcept>
#include <utility>

#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/net/net_peer.hpp"
#include "srf_engine/net/origin.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

std::vector<std::string> topics_of_type(const srf_engine::Json& app_info, const std::string& type) {
  std::set<std::string> found;
  if (app_info["endpoints"].is_array())
    for (const auto& endpoint : app_info["endpoints"].as_array())
      if (endpoint["publisher"].as_bool() && endpoint["type"].as_string() == type) found.insert(endpoint["topic"].as_string());
  return {found.begin(), found.end()};
}

TopicChoices topics_of_type(srf_engine::Context& context, const std::string& type, const std::string& app) {
  static const std::string kService = "srf/apps/";  // + App id 16 자리
  std::set<std::string> found;
  std::size_t answered = 0, silent = 0;
  if (app.empty() || app == context.name()) {
    ++answered;
    for (const auto& endpoint : context.topics().endpoints())
      if (endpoint.publisher && endpoint.type == type) found.insert(endpoint.topic);
  }
  if (const auto* network = context.peer_network(); network != nullptr) {
    for (const auto& service : network->remote_services()) {
      if (service.rfind(kService, 0) != 0) continue;
      const std::uint64_t id = std::strtoull(service.c_str() + kService.size(), nullptr, 16);
      if (id == context.id() || (!app.empty() && srf_engine::net::app_name(id) != app)) continue;
      try {
        const auto reply = srf_engine::Json::parse(context.services().call<srf_engine::msgs::Empty, srf_engine::msgs::String>(service, {}, srf_engine::net::app_id(id)).data);
        if (!reply || !(*reply)["endpoints"].is_array()) throw std::runtime_error("no endpoints");
        for (auto& topic : topics_of_type(*reply, type)) found.insert(std::move(topic));
        ++answered;
      } catch (const std::exception&) {  // 다른 App 의 것은 그대로 보인다
        ++silent;
      }
    }
  }
  return {{found.begin(), found.end()}, answered > 0 && silent == 0};
}

}  // namespace srf_viz::core
