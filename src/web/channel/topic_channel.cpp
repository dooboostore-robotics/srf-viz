#include "web/channel/topic_channel.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

#include "srf_engine/net/app_filter.hpp"
#include "srf_engine/net/net_protocol.hpp"
#include "srf_viz/web/websocket.hpp"
#include "web/channel/topic_rules.hpp"

namespace srf_viz::web {

namespace {

constexpr std::size_t kMaxPicked = 64;  // 한 화면이 고르는 App

// 브라우저가 보낸 글이 App 이름인가: "이름#id" · "/regex/" 는 고르는 글이라 로봇에게 다르게 읽힌다
bool is_app_name(const std::string& text) {
  if (text.empty() || text.size() > 255) return false;
  try {
    srf_engine::net::check_app_name(text);
    return true;
  } catch (const std::invalid_argument&) {
    return false;
  }
}

// 화면이 들고 있는 그 토픽의 값은 옛 것이다
std::string changed_message(const std::string& wire) {
  const std::string topic = topic_rules::base_topic(wire);
  srf_engine::Json message = srf_engine::Json::object();
  message["type"] = std::string("changed");
  message["topic"] = topic;
  message["origin"] = wire.size() > topic.size() ? wire.substr(topic.size() + 1) : std::string();
  return message.dump();
}

}  // namespace

struct TopicChannel::Subscriber {
  explicit Subscriber(std::shared_ptr<WebSocketSession> its) : session(std::move(its)) {}

  const std::shared_ptr<WebSocketSession> session;
  std::set<std::string> picked;  // subscribers_mutex_ · 이 화면이 고른 App (이름). 비면 아직 알리지 않았다
  // 아래는 cache_mutex_: 고른 동안만 받는 토픽 (set_on_demand) 가운데 이 화면이 듣는 것 · 이 화면이 마지막으로 받은 것 (낸 App 마다)
  std::set<std::string> listens;
  std::map<std::string, std::weak_ptr<const std::vector<std::uint8_t>>> given;
};

TopicChannel::TopicChannel(SendHandler send_frame) : send_frame_(std::move(send_frame)) {}

TopicChannel::~TopicChannel() = default;

std::shared_ptr<TopicChannel::Subscriber> TopicChannel::join(std::shared_ptr<WebSocketSession> session) {
  const auto subscriber = std::make_shared<Subscriber>(std::move(session));
  {
    std::lock_guard<std::mutex> lock(cache_mutex_);
    for (const auto& [topic_name, frames] : cache_) {
      if (on_demand_topics_.count(topic_rules::base_topic(topic_name)) != 0) continue;  // 듣는다고 할 때
      for (const auto& frame : frames) subscriber->session->send_binary(frame, topic_rules::delivery(topic_name, true));
    }
    std::lock_guard<std::mutex> subscribers_lock(subscribers_mutex_);  // 캐시를 준 뒤 목록에 들기 전에 온 것을 놓치지 않게 함께
    subscribers_.push_back(subscriber);
  }
  if (text_on_connect_) {
    if (const std::string text = text_on_connect_(); !text.empty()) subscriber->session->send_text(text);
  }
  return subscriber;
}

void TopicChannel::leave(const std::shared_ptr<Subscriber>& subscriber) {
  {
    std::lock_guard<std::mutex> lock(subscribers_mutex_);
    std::erase(subscribers_, subscriber);
  }
  tell_picked();
}

void TopicChannel::run(const std::shared_ptr<WebSocketSession>& session, WebPage& page) {
  const auto subscriber = join(session);
  try {
    while (auto message = session->receive()) {
      if (message->opcode == WebSocketSession::kBinary) pass_on(std::move(message->payload), page);
      else page.topic(false, [&] { hear(*subscriber, {message->payload.begin(), message->payload.end()}); });
    }
  } catch (...) {
    leave(subscriber);
    throw;
  }
  leave(subscriber);
}

void TopicChannel::pass_on(WebSocketSession::Bytes body, WebPage& page) const {
  const bool moves = !body.empty() && body.front() == kWebMoves;
  if (moves) body.erase(body.begin());
  const auto frame = srf_engine::net::decode_body(body);
  page.topic(moves, [&] { if (frame && send_frame_) send_frame_(*frame); });
}

void TopicChannel::hear(Subscriber& subscriber, const std::string& text) {
  const auto message = srf_engine::Json::parse(text);
  if (!message || !message->is_object()) return;
  const std::string type = (*message)["type"].as_string();
  if (type == "listen") listen(subscriber, *message);
  else if (type == "apps" && (*message)["names"].is_array()) pick(subscriber, (*message)["names"]);
}

void TopicChannel::pick(Subscriber& subscriber, const srf_engine::Json& names) {
  {
    std::lock_guard<std::mutex> lock(subscribers_mutex_);
    subscriber.picked.clear();
    for (const auto& name : names.as_array()) {
      if (subscriber.picked.size() == kMaxPicked) break;
      if (is_app_name(name.as_string())) subscriber.picked.insert(name.as_string());
    }
  }
  tell_picked();
}

void TopicChannel::tell_picked() {
  if (!picked_handler_) return;
  std::lock_guard<std::mutex> turn(picked_mutex_);
  std::set<std::string> all;
  {
    std::lock_guard<std::mutex> lock(subscribers_mutex_);
    for (const auto& subscriber : subscribers_) all.insert(subscriber->picked.begin(), subscriber->picked.end());
  }
  if (!all.empty()) picked_handler_({all.begin(), all.end()});
}

void TopicChannel::listen(Subscriber& subscriber, const srf_engine::Json& message) {
  std::set<std::string> topics;
  if (message["topics"].is_array())
    for (const auto& topic : message["topics"].as_array()) topics.insert(topic.as_string());
  std::lock_guard<std::mutex> lock(cache_mutex_);
  if (message["fresh"].as_bool(false)) subscriber.listens.clear(), subscriber.given.clear();  // 화면이 받은 것을 비웠다
  for (const auto& [topic_name, frames] : cache_) {
    const std::string topic = topic_rules::base_topic(topic_name);
    if (frames.empty() || on_demand_topics_.count(topic) == 0 || topics.count(topic) == 0 || subscriber.listens.count(topic) != 0) continue;
    if (subscriber.given[topic_name].lock() == frames.back()) continue;  // 전에 받은 그대로다 (화면이 들고 있다)
    subscriber.given[topic_name] = frames.back();
    subscriber.session->send_binary(frames.back(), topic_rules::delivery(topic_name, false, true));
  }
  // 그만 듣는 토픽: 가던 것은 그만 보낸다 (화면도 모으던 것을 버린다)
  std::erase_if(subscriber.given, [&](const auto& entry) {
    if (topics.count(topic_rules::base_topic(entry.first)) != 0 || !subscriber.session->drop(entry.first)) return false;
    subscriber.session->send_text(changed_message(entry.first));
    return true;
  });
  subscriber.listens = std::move(topics);
}

void TopicChannel::broadcast_binary(std::vector<std::uint8_t> body) {
  const auto topic_name = srf_engine::net::frame_topic(body);
  bool keep = topic_name && topic_rules::cacheable(*topic_name), keep_all = false, on_demand = false;
  if (topic_name) {
    std::lock_guard<std::mutex> lock(cache_mutex_);
    keep = keep || latched_topics_.count(topic_rules::base_topic(*topic_name)) != 0;
    keep_all = keep_all_topics_.count(topic_rules::base_topic(*topic_name)) != 0;
    on_demand = on_demand_topics_.count(topic_rules::base_topic(*topic_name)) != 0;
  }
  if (topic_name) {
    const int period = topic_rules::throttle_period_ms(*topic_name);
    if (period > 0) {
      std::lock_guard<std::mutex> lock(throttle_mutex_);
      const auto now = std::chrono::steady_clock::now();
      auto& last = last_forward_[*topic_name];
      if (last.time_since_epoch().count() != 0 &&
          now - last < std::chrono::milliseconds(period)) {
        return;  // 이번 프레임은 버린다 (렌더 주기보다 빠름)
      }
      last = now;
    }
  }
  std::vector<std::shared_ptr<Subscriber>> subscribers;
  {
    std::lock_guard<std::mutex> lock(subscribers_mutex_);
    subscribers = subscribers_;
  }
  if (subscribers.empty() && !keep) {
    return;  // 브라우저도 없고 캐시할 프레임도 아니면 만들지 않는다
  }
  auto frame = std::make_shared<const std::vector<std::uint8_t>>(std::move(body));
  const std::string name = topic_name ? *topic_name : std::string{};
  const bool newest = keep && topic_rules::base_topic(name) != "tf_static";
  std::unique_lock<std::mutex> cache_lock(cache_mutex_, std::defer_lock);
  if (keep) {
    cache_lock.lock();
    auto& frames = cache_[name];
    if (!newest) {
      // 정적 TF는 발행자별로 나뉘어 오므로 모두 보관한다. 늦게 붙은 브라우저가
      // map→odom만 또는 URDF 고정 관절만 받아 스캔/맵이 사라지는 문제를 막는다.
      if (frames.size() >= 64) {
        frames.erase(frames.begin());
      }
      frames.push_back(frame);
    } else {
      frames.assign(1, frame);
    }
    std::lock_guard<std::mutex> lock(subscribers_mutex_);  // 캐시를 바꾼 사이 붙은 화면까지
    subscribers = subscribers_;
  }
  for (const auto& subscriber : subscribers) {
    if (!subscriber->session->alive()) continue;
    if (keep && on_demand) {
      if (subscriber->listens.count(topic_rules::base_topic(name)) == 0) {
        if (subscriber->given.erase(name) != 0) {  // 듣지 않는 사이 바뀌었다: 들고 있던 것은 옛 것이다
          subscriber->session->send_text(changed_message(name));
        }
        continue;
      }
      subscriber->given[name] = frame;
    }
    subscriber->session->send_binary(frame, topic_rules::delivery(name, keep_all || keep, newest));
  }
}

void TopicChannel::broadcast_text(const std::string& text, bool keep) {
  std::vector<std::shared_ptr<Subscriber>> subscribers;
  {
    std::lock_guard<std::mutex> lock(subscribers_mutex_);
    subscribers = subscribers_;
  }
  for (const auto& subscriber : subscribers) subscriber->session->send_text(text, keep);
}

void TopicChannel::set_latched(const std::string& topic, bool latched) {
  std::lock_guard<std::mutex> lock(cache_mutex_);
  if (latched) {
    latched_topics_.insert(topic);
  } else {
    latched_topics_.erase(topic);
    std::erase_if(cache_, [&](const auto& entry) { return topic_rules::base_topic(entry.first) == topic; });  // 앱마다 따로 쌓인 것까지
  }
}

void TopicChannel::set_on_demand(const std::string& topic) {
  std::lock_guard<std::mutex> lock(cache_mutex_);
  on_demand_topics_.insert(topic);
}

void TopicChannel::forget(const std::string& topic) {
  std::lock_guard<std::mutex> lock(cache_mutex_);
  std::erase_if(cache_, [&](const auto& entry) { return topic_rules::base_topic(entry.first) == topic; });
}

void TopicChannel::set_keep_all(const std::string& topic, bool keep_all) {
  std::lock_guard<std::mutex> lock(cache_mutex_);
  if (keep_all) keep_all_topics_.insert(topic);
  else keep_all_topics_.erase(topic);
}

void TopicChannel::clear_cache() {
  std::lock_guard<std::mutex> lock(cache_mutex_);
  cache_.clear();
}

}  // namespace srf_viz::web
