#include "srf_viz/core/models/topics/topic_detail.hpp"

#include <cstdio>

#include "srf_viz/core/app_label.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

namespace {

std::string seconds(double value) {
  if (!(value > 0.0)) return tr("srf-viz.topic_detail.none");
  char text[32];
  std::snprintf(text, sizeof(text), "%g s", value);
  return text;
}

std::string qos_text(const srf_engine::QoS& qos) {
  return std::string("depth ") + (qos.depth ? std::to_string(*qos.depth) : tr("srf-viz.topic_detail.unlimited")) + (qos.latched() ? " · transient_local" : " · volatile") +
         " · lifespan " + seconds(qos.lifespan) + " · deadline " + seconds(qos.deadline);
}

unsigned long long count(std::uint64_t value) { return value; }

std::string stats_text(const srf_engine::SubscriptionStats& stats) {
  char age[32] = "?";  // 아직 못 받았거나 시계 차이를 모른다
  if (stats.age >= 0.0) std::snprintf(age, sizeof(age), stats.age < 0.01 ? "%.1f ms" : stats.age < 1.0 ? "%.0f ms" : "%.2f s", stats.age < 1.0 ? stats.age * 1e3 : stats.age);
  return i18n::text("srf-viz.topic_detail.received_dropped_queue_full_late", count(stats.received), count(stats.dropped + stats.expired), count(stats.dropped), count(stats.expired), age, count(stats.deadline_missed),
                    stats.late ? tr("srf-viz.topic_detail.nothing_arrives_now") : "", count(stats.incompatible));
}

srf_engine::Json list(const std::vector<TopicDetail::Endpoint>& endpoints) {
  auto out = srf_engine::Json::array();
  for (const auto& endpoint : endpoints) {
    auto json = srf_engine::Json::object();
    json["app"] = endpoint.app;
    json["node"] = endpoint.node;
    json["node_class"] = endpoint.node_class;
    json["qos"] = endpoint.qos;
    json["stats"] = endpoint.stats;
    json["attention"] = endpoint.attention;
    out.push(std::move(json));
  }
  return out;
}

}  // namespace

TopicDetail TopicDetail::ask(srf_engine::Context& context, const std::string& topic) { return from(srf_engine::net::topic_detail(context, topic)); }

TopicDetail TopicDetail::from(const srf_engine::net::TopicDetail& detail) {
  TopicDetail out{detail.topic, detail.type.empty() ? "?" : detail.type, {}, {}, detail.unknown};
  const auto row = [](const srf_engine::net::AppEndpoint& endpoint, std::string stats) {
    return Endpoint{app_label(endpoint.app, endpoint.app_id), srf_engine::net::app_tag(endpoint.node.empty() ? "?" : endpoint.node, endpoint.node_id, 6), endpoint.node_class.empty() ? "?" : endpoint.node_class,
                    qos_text(endpoint.qos), std::move(stats), endpoint.stats.attention()};
  };
  for (const auto& endpoint : detail.publishers) out.publishers.push_back(row(endpoint, ""));
  for (const auto& endpoint : detail.subscriptions) out.subscriptions.push_back(row(endpoint, stats_text(endpoint.stats)));
  return out;
}

srf_engine::Json TopicDetail::json() const {
  auto out = srf_engine::Json::object();
  out["topic"] = topic;
  out["type"] = type;
  out["publishers"] = list(publishers);
  out["subscriptions"] = list(subscriptions);
  auto silent = srf_engine::Json::array();
  for (const auto& app : unknown) silent.push(app);
  out["unknown"] = std::move(silent);
  return out;
}

}  // namespace srf_viz::core
