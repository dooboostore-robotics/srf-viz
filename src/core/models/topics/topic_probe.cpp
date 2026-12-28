#include "srf_viz/core/models/topics/topic_probe.hpp"

#include <exception>
#include <utility>

#include "srf_engine/context.hpp"
#include "srf_engine/net/origin.hpp"
#include "srf_engine/net/topic_codec.hpp"
#include "srf_engine/util/i18n.hpp"

namespace srf_viz::core {

TopicProbe::TopicProbe(std::string name, std::string type, Dispatcher& dispatcher, Robots& apps, const srf_engine::net::TopicType* codec)
    : SlotBase(std::move(name), std::move(type), dispatcher, apps), codec_(codec) {}

std::shared_ptr<TopicProbe> TopicProbe::open(srf_engine::Context& context, Dispatcher& dispatcher, Robots& apps, std::string name,
                                             std::string type) {
  const auto* codec = srf_engine::net::find_topic_type(std::string_view(type));
  std::shared_ptr<TopicProbe> probe(new TopicProbe(std::move(name), std::move(type), dispatcher, apps, codec));
  if (codec == nullptr || codec->subscribe == nullptr) return probe;
  // 콜백은 약한 참조로: 도는 중인 콜백이 probe 를 붙들어, 끊긴 뒤에도 지워진 것을 만지지 않는다
  std::weak_ptr<TopicProbe> weak = probe;
  try {
    probe->subscription_ = codec->subscribe(
        context.topics(), probe->name(),
        [weak](const void* message) {
          const auto from = srf_engine::net::message_origin();
          if (const auto live = weak.lock()) live->accept(from.name, from.node, message);
        },
        srf_engine::QOS_DEFAULT);
  } catch (const std::exception& e) {
    probe->error_ = srf_engine::i18n::local_message(e);
  }
  return probe;
}

TopicProbe::~TopicProbe() { stop(); }

void TopicProbe::stop() {
  if (subscription_) subscription_->cancel();
}

bool TopicProbe::has_json() const { return codec_ != nullptr && codec_->to_json != nullptr; }

void TopicProbe::accept(const std::string& origin, const std::string& node, const void* message) {
  apps_.seen(origin);
  const auto now = Clock::now();
  bool sample = false;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    Entry& entry = by_app_[origin];
    entry.rate.tick(now);
    entry.sequence = ++sequence_;
    // shortcut: 잴 차례가 아닌 메시지는 내용을 버린다 — 마지막 메시지가 kSampleEvery 안에 왔다 끊기면 그 앞 것이 남는다.
    //   늘 최신이 필요해지면 코덱에 복사 (clone) 를 더해 마지막 것을 쥐었다가 화면이 읽을 때 바꾼다
    //   노드마다 잰다: latched 는 두 노드의 것이 한꺼번에 온다 (map_server 와 cartographer 의 map) — 옛것을 두고 새것을 버리지 않게
    if (Clock::time_point& sampled = entry.sampled[node]; now - sampled >= kSampleEvery) {
      sampled = now;
      sample = true;
    }
  }
  if (sample) {
    // 직렬화 · JSON 은 잠금 밖에서 (화면이 읽는 동안 막지 않게)
    srf_engine::net::RpcWriter writer;
    codec_->encode(writer, message);
    std::string json;
    if (codec_->to_json != nullptr) codec_->to_json(json, message);
    std::lock_guard<std::mutex> lock(mutex_);
    Entry& entry = by_app_[origin];
    entry.bytes = writer.data.size();
    entry.json = std::move(json);
  }
  received(origin);
}

std::optional<TopicProbe::Sample> TopicProbe::sample_from(const std::string& app) const {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto found = by_app_.find(app);
  if (found == by_app_.end()) return std::nullopt;
  const Entry& entry = found->second;
  return Sample{entry.rate.hz(), entry.rate.count(), entry.bytes, entry.json, entry.rate.age()};
}

std::optional<std::string> TopicProbe::shown_app() const {
  const std::string focus = apps_.focus();
  std::lock_guard<std::mutex> lock(mutex_);
  if (!focus.empty()) return by_app_.count(focus) != 0 ? std::optional<std::string>(focus) : std::nullopt;
  const std::pair<const std::string, Entry>* newest = nullptr;
  for (const auto& item : by_app_) {
    if (newest == nullptr || item.second.sequence > newest->second.sequence) newest = &item;
  }
  return newest == nullptr ? std::nullopt : std::optional<std::string>(newest->first);
}

std::vector<std::string> TopicProbe::robots() const {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<std::string> names;
  for (const auto& [app, entry] : by_app_) names.push_back(app);
  return names;
}

void TopicProbe::clear() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    by_app_.clear();
  }
  bumped();
}

}  // namespace srf_viz::core
