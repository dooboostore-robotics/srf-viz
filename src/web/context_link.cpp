#include "srf_viz/web/context_link.hpp"

#include "srf_engine/net/origin.hpp"

#include <set>

#include <chrono>
#include <cstdio>
#include <map>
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
            if (from.remote()) {  // App 단위 구독: 끈 App 의 것은 넘기지 않는다
              std::lock_guard<std::mutex> lock(muted_mutex);
              if (const auto it = muted.find(name); it != muted.end() && it->second.count(from.name) != 0) return;
            }
            srf_engine::net::RpcWriter writer;
            codec->encode(writer, message);
            // 로봇 둘이 같은 이름의 토픽을 내도 브라우저가 가를 수 있게, 낸 앱을 "토픽\0이름#id" 로 붙인다 (이 App 안에서 낸 것은 그대로)
            std::string wire_name = name;
            if (from.remote()) {
              wire_name += '\0' + srf_engine::net::app_tag(from.name, from.id, 16);  // 16자리 전부 — 같은 이름의 로봇을 브라우저가 가르고 그 하나에게 보낸다
            }
            handler(srf_engine::net::Frame{srf_engine::net::kFrameTopic, std::move(wire_name), kind, std::move(writer.data)});
          },
          topic.qos);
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
    bool last = connected();
    StatusHandler handler;
    {
      std::lock_guard<std::mutex> lock(handler_mutex);
      handler = status_handler;
    }
    if (handler) {
      handler(last);
    }
    bool receiving = false;
    while (!status_stop.load()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(250));
      if (const auto* peer = context.peer_network(); peer != nullptr && incoming_handler) {
        const auto incoming = peer->incoming();
        if (!incoming.empty() || receiving) incoming_handler(incoming);
        receiving = !incoming.empty();
      }
      const bool now_connected = connected();
      if (now_connected == last) {
        continue;
      }
      last = now_connected;
      {
        std::lock_guard<std::mutex> lock(handler_mutex);
        handler = status_handler;
      }
      if (handler) {
        handler(last);
      }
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
    const srf_engine::QoS qos = frame.kind == srf_engine::net::Kind::Twist ? srf_engine::QOS_CMD_VEL : frame.kind == srf_engine::net::Kind::String ? srf_engine::QOS_KEEP_ALL : srf_engine::QOS_DEFAULT;
    // 토픽 "이름\0a,b": 연결된 App a · b 에게만 (publish to). 이름뿐이면 지금까지처럼 모두에게
    const auto nul = frame.topic.find('\0');
    const std::string topic = frame.topic.substr(0, nul);
    if (nul == std::string::npos) {
      codec->publish(context.topics(), topic, message, qos);
      return true;
    }
    for (std::size_t begin = nul + 1; begin <= frame.topic.size();) {
      std::size_t end = frame.topic.find(',', begin);
      if (end == std::string::npos) end = frame.topic.size();
      if (end > begin) {
        srf_engine::net::AppFilter app;
        try {
          app = srf_engine::net::parse_app(frame.topic.substr(begin, end - begin));
        } catch (const std::invalid_argument&) {
          return false;  // 브라우저가 준 글이다
        }
        const srf_engine::net::detail::PublishTargetScope target(app);
        codec->publish(context.topics(), topic, message, qos);
      }
      begin = end + 1;
    }
    return true;
  }

  srf_engine::Context& context;
  std::map<std::string, std::shared_ptr<srf_engine::detail::SubscriptionBase>> subscriptions;
  std::mutex handler_mutex;
  mutable std::mutex muted_mutex;
  std::map<std::string, std::set<std::string>> muted;  // 토픽 → 넘기지 않을 App 이름
  FrameHandler frame_handler;
  StatusHandler status_handler;
  IncomingHandler incoming_handler;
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

void ContextLink::set_app_muted(const std::string& topic, const std::string& app, bool muted) {
  if (!impl_) return;
  std::lock_guard<std::mutex> lock(impl_->muted_mutex);
  auto& apps = impl_->muted[topic];
  if (muted) apps.insert(app);
  else apps.erase(app);
}

std::vector<std::string> ContextLink::muted_apps(const std::string& topic) const {
  if (!impl_) return {};
  std::lock_guard<std::mutex> lock(impl_->muted_mutex);
  const auto it = impl_->muted.find(topic);
  return it == impl_->muted.end() ? std::vector<std::string>{} : std::vector<std::string>(it->second.begin(), it->second.end());
}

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

bool ContextLink::send(const srf_engine::net::Frame& frame) { return impl_ && impl_->send(frame); }

}  // namespace srf_viz::web
