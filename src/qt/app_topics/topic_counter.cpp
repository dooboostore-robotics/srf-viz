#include "topic_counter.hpp"

#include "srf_engine/context.hpp"
#include "srf_engine/net/message_origin.hpp"
#include "srf_engine/net/topic_codec.hpp"
#include "srf_engine/qos.hpp"

namespace srf_viz::qt {

std::unique_ptr<TopicCounter> TopicCounter::open(srf_engine::Context& context, const std::string& node, const std::string& topic, const std::string& type, bool from_remote) {
  const auto* codec = srf_engine::net::find_topic_type(type);
  if (codec == nullptr) return nullptr;
  std::unique_ptr<TopicCounter> out(new TopicCounter(type, from_remote));
  out->subscription_ = codec->subscribe(
      context.topics(), topic,
      [heard = out->heard_](const void*) {
        const auto from = srf_engine::net::message_origin();
        std::lock_guard<std::mutex> lock(heard->mutex);
        heard->all.tick();
        if (from.remote()) heard->apps[from.name].tick();
      },
      srf_engine::QOS_DEFAULT, node);
  return out;
}

TopicCounter::~TopicCounter() {
  if (subscription_) subscription_->cancel();
}

core::Rate TopicCounter::rate(const std::string& app) const {
  std::lock_guard<std::mutex> lock(heard_->mutex);
  if (app.empty()) return heard_->all;
  const auto found = heard_->apps.find(app);
  return found == heard_->apps.end() ? core::Rate{} : found->second;
}

}  // namespace srf_viz::qt
