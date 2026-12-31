#include "srf_viz/web/context_link.hpp"

#include "srf_engine/log/log.hpp"
#include "srf_engine/net/publish_target_scope.hpp"
#include "srf_engine/util/strings.hpp"


#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <map>
#include <optional>
#include <stdexcept>
#include <utility>

namespace srf_viz::web {

struct ContextLink::Impl {
  explicit Impl(srf_engine::Context& context_value) : context(context_value) {}
  ~Impl() { shutdown(); }

  void start() {
    if (started.exchange(true)) {
      return;
    }
    stopping.store(false);
    status_stop.store(false);
    status_thread = std::thread([this] { status_loop(); });
  }

  bool subscribe(const TopicSpec& topic) {
    const auto* codec = srf_engine::net::find_topic_type(topic.kind);
    if (codec == nullptr || topic.name.empty() || subscriptions.count(topic.name) != 0) {
      return false;
    }
    try {
      const std::string name = topic.name;
      const srf_engine::net::Kind kind = topic.kind;
      auto subscription = codec->subscribe(
          context.topics(), name,
          [this, name, kind, codec](const void* message) {
            if (stopping.load()) {
              return;
            }
            FrameHandler handler;
            {
              std::lock_guard<std::mutex> lock(handler_mutex);
              handler = frame_handler;
            }
            if (!handler) {
              return;
            }
            const auto from = srf_engine::net::message_origin();
            if (from.remote() && reception.muted(name, from.name)) return;
            srf_engine::net::RpcWriter writer;
            codec->encode(writer, message);
            // 로봇 둘이 같은 이름의 토픽을 내도 브라우저가 가를 수 있게, 낸 앱을 "토픽\0이름#id" 로 붙인다 (이 App 안에서 낸 것은 그대로)
            std::string wire_name = name;
            if (from.remote()) {
              wire_name += '\0' + srf_engine::net::app_tag(from.name, from.id, 16);  // 16자리 전부 — 같은 이름의 로봇을 브라우저가 가르고 그 하나에게 보낸다
            }
            handler(srf_engine::net::Frame{srf_engine::net::kFrameTopic, std::move(wire_name), kind, std::move(writer.data)});
          },
          topic.qos, reception.node());
      if (topic.from_all) reception.from_all(name);
      subscriptions.emplace(name, std::move(subscription));
      return true;
    } catch (...) {
      return false;
    }
  }

  bool unsubscribe(const std::string& name) {
    auto found = subscriptions.find(name);
    if (found == subscriptions.end()) {
      return false;
    }
    found->second->cancel();
    subscriptions.erase(found);
    return true;
  }

  bool subscribed(const std::string& name) const {
    return subscriptions.count(name) != 0;
  }

  void shutdown() {
    status_stop.store(true);
    if (status_thread.joinable()) {
      status_thread.join();
    }
    for (auto& [name, subscription] : subscriptions) {
      (void)name;
      subscription->cancel();
    }
    subscriptions.clear();
    started.store(false);
  }

  bool connected() const {
    const auto* peer = context.peer_network();
    if (peer == nullptr) {
      return true;  // local-only Context
    }
    return !peer->peer_endpoints().empty();
  }

  std::string endpoint() const {
    const auto* peer = context.peer_network();
    if (peer == nullptr) {
      return "local";
    }
    const auto endpoints = peer->peer_endpoints();
    if (endpoints.empty()) {
      return "peer: waiting";
    }
    std::string text = "peer: ";
    for (std::size_t i = 0; i < endpoints.size(); ++i) {
      if (i != 0) {
        text += ",";
      }
      text += endpoints[i];
    }
    return text;
  }

  void status_loop() {
    std::optional<bool> last;
    bool receiving = false;
    std::string failed;  // 같은 까닭은 한 번만 적는다
    while (!status_stop.load()) {
      try {
        tell_status(last, receiving);
      } catch (const std::exception& error) {
        if (failed != error.what()) srf_engine::system_log(srf_engine::LogLevel::Error, "viz_web", "the status was not told: %s", error.what());
        failed = error.what();
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }
  }

  // last: 마지막으로 알린 연결 (처음에는 없다). 처리기가 던지면 그대로라 다음에 다시 알린다. receiving: 큰 것을 받는 중이라고 알렸다
  void tell_status(std::optional<bool>& last, bool& receiving) {
    if (const bool now = connected(); last != now) {
      StatusHandler handler;
      {
        std::lock_guard<std::mutex> lock(handler_mutex);
        handler = status_handler;
      }
      if (handler) handler(now);
      last = now;
    }
    if (const auto* peer = context.peer_network(); peer != nullptr && incoming_handler) {
      const auto incoming = peer->incoming();
      if (!incoming.empty() || receiving) incoming_handler(incoming);
      receiving = !incoming.empty();
    }
  }

  bool send(const srf_engine::net::Frame& frame) {
    if (frame.type != srf_engine::net::kFramePublish) {
      return false;
    }
    const auto* codec = srf_engine::net::find_topic_type(frame.kind);
    if (codec == nullptr) {
      return false;
    }
    const auto message = codec->decode(frame.payload.data(), frame.payload.size());
    if (!message) {
      return false;
    }
    // 문자열 (터미널 입력 같은 명령) 은 버리지 않는다 — KEEP_LAST 면 선이 막힐 때 오래된 것부터 버려 글자가 빠진다
    // 그림 (브라우저의 카메라) 은 반대로 새 것만 쓸모 있다: 로봇까지의 선이 막히면 옛 것부터 버린다
    const auto qos_of = [](srf_engine::net::Kind kind) {
      switch (kind) {
        case srf_engine::net::Kind::Twist: return srf_engine::QOS_CMD_VEL;
        case srf_engine::net::Kind::String: return srf_engine::QOS_KEEP_ALL;
        case srf_engine::net::Kind::Image: return srf_engine::QOS_SENSOR_DATA;
        default: return srf_engine::QOS_DEFAULT;
      }
    };
    const srf_engine::QoS qos = qos_of(frame.kind);
    // 토픽 "이름\0a\0/b.*/": 고른 App 들에게만, 저마다 한 번 (publish to). 이름뿐이면 모두에게
    const auto nul = frame.topic.find('\0');
    const std::string topic = frame.topic.substr(0, nul);
    if (nul == std::string::npos) {
      codec->publish(context.topics(), topic, message, qos);
      return true;
    }
    const srf_engine::net::detail::PublishTargetScope target(srf_engine::net::AppFilter(srf_engine::strings::split(frame.topic.substr(nul + 1), '\0')));
    codec->publish(context.topics(), topic, message, qos);
    return true;
  }

  srf_engine::Context& context;
  core::Reception reception{context, "viz_web"};
  std::map<std::string, std::shared_ptr<srf_engine::detail::SubscriptionBase>> subscriptions;
  std::mutex handler_mutex;
  FrameHandler frame_handler;
  StatusHandler status_handler;
  IncomingHandler incoming_handler;
  std::atomic<std::int64_t> refused_at{-1};  // 못 낸 것을 알린 초: 브라우저가 쏟아내도 초마다 한 줄
  std::atomic<bool> started{false};
  std::atomic<bool> stopping{false};
  std::atomic<bool> status_stop{true};
  std::thread status_thread;
};

ContextLink::ContextLink(srf_engine::Context& context) : impl_(std::make_unique<Impl>(context)) {}
ContextLink::~ContextLink() { shutdown(); }

void ContextLink::set_frame_handler(FrameHandler handler) {
  std::lock_guard<std::mutex> lock(impl_->handler_mutex);
  impl_->frame_handler = std::move(handler);
}

void ContextLink::set_status_handler(StatusHandler handler) {
  std::lock_guard<std::mutex> lock(impl_->handler_mutex);
  impl_->status_handler = std::move(handler);
}

void ContextLink::set_incoming_handler(IncomingHandler handler) { impl_->incoming_handler = std::move(handler); }

void ContextLink::start() { impl_->start(); }

bool ContextLink::subscribe(const TopicSpec& topic) { return impl_ && impl_->subscribe(topic); }

bool ContextLink::unsubscribe(const std::string& name) { return impl_ && impl_->unsubscribe(name); }

core::Reception& ContextLink::reception() { return impl_->reception; }

bool ContextLink::subscribed(const std::string& name) const {
  return impl_ && impl_->subscribed(name);
}

void ContextLink::shutdown() {
  if (impl_) {
    impl_->stopping.store(true);
    impl_->shutdown();
  }
}

bool ContextLink::connected() const { return impl_ && impl_->connected(); }

std::string ContextLink::endpoint() const { return impl_ ? impl_->endpoint() : std::string{}; }

bool ContextLink::send(const srf_engine::net::Frame& frame) {
  try {
    return impl_ && impl_->send(frame);
  } catch (const std::exception& error) {  // 브라우저가 준 것이다: App 을 고르는 글이 틀렸거나, 있는 토픽에 다른 종류를 냈다
    const auto now = std::chrono::steady_clock::now().time_since_epoch() / std::chrono::seconds(1);
    if (impl_->refused_at.exchange(now) == now) return false;
    std::string why = std::string(error.what()).substr(0, 200);
    std::replace_if(why.begin(), why.end(), [](unsigned char c) { return std::iscntrl(c) != 0; }, '?');  // 브라우저가 준 글이 섞일 수 있다: 터미널을 바꾸는 글자를 찍지 않는다
    srf_engine::system_log(srf_engine::LogLevel::Warn, "viz_web", "a message of a browser was not published: %s", why.c_str());
    return false;
  }
}

}  // namespace srf_viz::web
