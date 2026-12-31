#include "web/channel/web_page.hpp"

#include <algorithm>
#include <chrono>
#include <functional>
#include <utility>

#include "web/channel/web_socket_session.hpp"

namespace srf_viz::web {

namespace {
constexpr std::size_t kMostHeld = 256;
constexpr std::chrono::seconds kLastWords{1};
}  // namespace

bool WebPage::take(Line line) {
  const std::lock_guard<std::mutex> lock(mutex_);
  return !closed_ && !std::exchange(taken_[at(line)], true);
}

void WebPage::attach(Line line, const std::shared_ptr<WebSocketSession>& session) {
  const std::lock_guard<std::mutex> lock(mutex_);
  sessions_[at(line)] = session;
  if (closed_) session->hang_up();
}

void WebPage::leave(Line line) {
  std::unique_lock<std::mutex> lock(mutex_);
  taken_[at(line)] = false;
  const bool first = !std::exchange(closed_, true);
  held_.clear();
  left_.notify_all();
  if (!first) return;
  left_.wait_for(lock, kLastWords, [this] { return std::none_of(taken_.begin(), taken_.end(), std::identity{}); });
  for (const auto& one : sessions_)
    if (const auto session = one.lock()) session->hang_up();
}

void WebPage::topic(bool moves, const std::function<void()>& pass) {
  const struct Done {  // 던져도 센다: 아니면 이 뒤에 하려던 멈춤이 영영 기다린다
    ~Done() { page.end_topic(); }
    WebPage& page;
  } done{*this};
  if (!moves || begin_publish()) pass();  // 잠그지 않고: 발행이 막혀도 E-STOP 은 지나간다
}

void WebPage::end_topic() {
  const std::lock_guard<std::mutex> lock(mutex_);
  publishing_ = false;
  ++arrived_[at(Line::Topic)];
  for (const Call& stop : std::exchange(after_publish_, {})) stop.run({});
  run_ready();
}

// 움직이는 토픽을 내도 되나. 되면 다 낼 때까지 멈춤이 앞지르지 않는다
bool WebPage::begin_publish() {
  const std::lock_guard<std::mutex> lock(mutex_);
  return publishing_ = !closed_ && arrived_[at(Line::Topic)] >= (*stopped_)[at(Line::Topic)];
}

void WebPage::call(Line line, Call call) {
  const std::lock_guard<std::mutex> lock(mutex_);
  const std::uint64_t number = arrived_[at(line)]++;
  call.sent[at(line)] = number;  // 같은 소켓의 것은 온 차례가 보낸 차례다
  if (call.turn == WebRpc::Turn::Stop || call.turn == WebRpc::Turn::EStop) {
    for (std::size_t i = 0; i < kLines; ++i) (*stopped_)[i] = std::max((*stopped_)[i].load(), call.sent[i]);
    refuse_before_stop();
    if (!publishing_ || call.turn == WebRpc::Turn::EStop) call.run({});
    else if (after_publish_.size() >= kMostHeld && std::any_of(after_publish_.begin(), after_publish_.end(), [&call](const Call& one) { return one.what == call.what; })) call.refuse("srf-viz.web_page.the_same_stop_waits");
    else after_publish_.push_back(std::move(call));
  } else if (closed_) {
    return;
  } else if (call.turn == WebRpc::Turn::AtOnce) {
    call.run({});
  } else if (call.turn == WebRpc::Turn::InOrder && number < (*stopped_)[at(line)]) {
    call.refuse("srf-viz.web_page.sent_before_a_stop");
  } else {
    if (held_.size() == kMostHeld) {
      held_.front().call.refuse("srf-viz.web_page.too_many_waiting");
      held_.pop_front();
    }
    held_.push_back({line, number, std::move(call)});
  }
  run_ready();
}

void WebPage::skip(Line line) {
  const std::lock_guard<std::mutex> lock(mutex_);
  ++arrived_[at(line)];
  run_ready();
}

void WebPage::refuse_before_stop() {
  std::erase_if(held_, [this](const Held& held) {
    if (held.call.turn == WebRpc::Turn::Query || held.number >= (*stopped_)[at(held.line)]) return false;
    held.call.refuse("srf-viz.web_page.sent_before_a_stop");
    return true;
  });
}

WebRpc::Still WebPage::still(const Held& held) const {
  return [stopped = stopped_, line = at(held.line), number = held.number] { return number >= (*stopped)[line]; };
}

// 먼저 보낸 것이 다 왔고, 그 가운데 아직 기다리는 부르기가 없다
bool WebPage::ready(const Held& held) const {
  if (!after_publish_.empty()) return false;
  for (std::size_t i = 0; i < kLines; ++i)
    if (arrived_[i] < held.call.sent[i]) return false;
  return std::none_of(held_.begin(), held_.end(), [&held](const Held& other) { return other.number < held.call.sent[at(other.line)]; });
}

void WebPage::run_ready() {
  for (;;) {
    const auto next = std::find_if(held_.begin(), held_.end(), [this](const Held& held) { return ready(held); });
    if (next == held_.end()) return;
    const Call call = std::move(next->call);
    const auto its = still(*next);
    held_.erase(next);
    call.run(its);
  }
}

}  // namespace srf_viz::web
