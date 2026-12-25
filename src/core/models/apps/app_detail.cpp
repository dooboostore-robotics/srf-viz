#include "srf_viz/core/models/apps/app_detail.hpp"

#include "srf_viz/core/app_label.hpp"

#include <algorithm>
#include <set>

#include "srf_engine/util/json.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

namespace {
std::vector<std::string> strings(const srf_engine::Json& array) {
  std::vector<std::string> out;
  if (array.is_array()) {
    for (const auto& item : array.as_array()) out.push_back(item.as_string());
  }
  return out;
}

bool has(const std::vector<std::string>& list, const std::string& value) {
  return std::find(list.begin(), list.end(), value) != list.end();
}
}  // namespace

std::optional<AppInterfaces> AppInterfaces::parse(const std::string& id, std::string_view text) {
  const auto json = srf_engine::Json::parse(text);
  if (!json || !json->is_object()) return std::nullopt;
  return AppInterfaces{app_label((*json)["app"].as_string(), id), strings((*json)["publishes"]),
                       strings((*json)["subscribes"]), strings((*json)["services"])};
}

AppDetail AppDetail::compose(const std::string& id, const std::map<std::string, AppInterfaces>& replies,
                             const std::string& call_error) {
  AppDetail detail;
  detail.id = id;
  const auto mine = replies.find(id);
  if (mine == replies.end()) {
    detail.error = call_error.empty() ? tr("srf-viz.common.no_answer_disconnected") : call_error;
    return detail;
  }
  detail.publishes = mine->second.publishes;
  detail.subscribes = mine->second.subscribes;
  detail.services = mine->second.services;
  // App 마다 원래 내는 토픽은 겹침이 아니다
  static const std::set<std::string> kEveryApp = {"rosout", "diagnostics", "parameter_events", "srf/apps"};
  for (const auto& [other_id, other] : replies) {
    if (other_id == id) continue;
    for (const auto& topic : detail.publishes) {
      if (!kEveryApp.count(topic) && has(other.publishes, topic)) detail.shared_topics[topic].push_back(other.label);
    }
    for (const auto& service : detail.services) {
      if (has(other.services, service)) detail.shared_services[service].push_back(other.label);
    }
  }
  return detail;
}

}  // namespace srf_viz::core
