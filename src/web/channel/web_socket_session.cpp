#include "web/channel/web_socket_session.hpp"

#include <algorithm>
#include <exception>
#include <utility>

#include "srf_engine/log/log.hpp"
#include "srf_viz/web/websocket.hpp"
#include "web/connection/connection.hpp"

namespace srf_viz::web {

namespace {
constexpr std::size_t kMaxQueue = 256;
constexpr std::size_t kMostKept = 4096;  // 버리지 않는 글: 멈춤 하나가 줄에 선 것을 한꺼번에 거절하면 잠깐 kMaxQueue 를 넘는다
}  // namespace

WebSocketSession::WebSocketSession(std::shared_ptr<Connection> connection) : connection_(std::move(connection)) {
  writer_ = std::thread([this] {
    try {
      write_loop();
    } catch (const std::exception& error) {  // 이 브라우저만 끊긴다
      srf_engine::system_log(srf_engine::LogLevel::Error, "viz_web", "a connection ended: %s", error.what());
      hang_up();
    }
  });
}

WebSocketSession::~WebSocketSession() { stop(); }

std::optional<WebSocketSession::Message> WebSocketSession::receive() {
  for (;;) {  // 끊은 뒤에도 이미 와 있던 것은 읽는다: 마지막 멈춤일 수 있다
    bool final = true;
    std::uint8_t opcode = 0;
    Bytes payload;
    if (!websocket_read_frame(*connection_, final, opcode, payload)) return std::nullopt;
    if (opcode < 0x8 && (!final || opcode == 0)) {
      if ((opcode == 0) != (split_opcode_ != 0) || split_.size() + payload.size() > kWebMostIn) return std::nullopt;  // 차례가 틀렸거나 너무 크다
      if (opcode != 0) split_opcode_ = opcode;
      split_.insert(split_.end(), payload.begin(), payload.end());
      if (!final) continue;
      opcode = std::exchange(split_opcode_, std::uint8_t{0}), payload = std::exchange(split_, {});
    }
    if (opcode == kText || opcode == kBinary) return Message{opcode, std::move(payload)};
    if (opcode == 0x8) return std::nullopt;
    if (opcode == 0x9) enqueue(0xA, std::make_shared<const Bytes>(std::move(payload)), {.key = {}, .keep = true});
  }
}

void WebSocketSession::send_text(const std::string& text, bool keep) {
  enqueue(kText, std::make_shared<const Bytes>(text.begin(), text.end()), {.key = {}, .keep = keep});
}

void WebSocketSession::send_binary(std::shared_ptr<const Bytes> frame, Delivery delivery) { enqueue(kBinary, std::move(frame), std::move(delivery)); }

void WebSocketSession::enqueue(std::uint8_t opcode, std::shared_ptr<const Bytes> frame, Delivery delivery) {
  bool full = false;
  {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    if (!alive()) return;
    const auto same = [&](const Item& item) { return item.opcode == kBinary && item.key == delivery.key; };
    if (opcode == kBinary && delivery.replaces_waiting) {
      for (auto it = queue_.rbegin(); it != queue_.rend(); ++it) {
        if (same(*it)) {
          it->frame = std::move(frame);
          queue_cv_.notify_one();
          return;
        }
      }
    }
    if (delivery.newest) {
      std::erase_if(queue_, same);
      std::erase_if(bulk_, same);
      if (sending_.frame && same(sending_) && replaced_.insert(delivery.key).second) sending_ = {};  // 두 번 이어서는 아니다: 느린 브라우저에서 자주 바뀌는 지도가 영영 안 가지 않게
    }
    // 큰 것은 뒷줄에서 조각으로: 앞줄 (작은 것) 이 비는 사이마다 하나씩. 같은 key 는 차례를 지키려고 그 뒤에 선다
    const bool behind = (sending_.frame && same(sending_)) || std::any_of(bulk_.begin(), bulk_.end(), same);
    const bool big = opcode == kBinary && (behind || frame->size() > kWebPartAbove);
    (big ? bulk_ : queue_).push_back(Item{opcode, std::move(delivery.key), std::move(frame), delivery.keep});
    while (queue_.size() + bulk_.size() > kMaxQueue) {
      const auto droppable = [](const Item& item) { return !item.keep; };
      if (const auto victim = std::find_if(bulk_.begin(), bulk_.end(), droppable); victim != bulk_.end()) {
        bulk_.erase(victim);
        continue;
      }
      auto victim = std::find_if(queue_.begin(), queue_.end(), droppable);
      if (victim == queue_.end()) victim = std::find_if(queue_.begin(), queue_.end(), [](const Item& item) { return item.opcode != kText; });
      if (victim == queue_.end()) {
        full = queue_.size() + bulk_.size() > kMostKept;
        if (full) alive_.store(false);
        break;
      }
      queue_.erase(victim);
    }
  }
  queue_cv_.notify_one();
  if (full) {
    srf_engine::system_log(srf_engine::LogLevel::Warn, "viz_web", "a browser does not take its answers: disconnected");
    connection_->shutdown();
  }
}

bool WebSocketSession::drop(const std::string& key) {
  std::lock_guard<std::mutex> lock(queue_mutex_);
  const auto same = [&](const Item& item) { return item.opcode == kBinary && item.key == key; };
  const bool was_sending = sending_.frame && same(sending_);
  if (was_sending) sending_ = {};
  return std::erase_if(queue_, same) + std::erase_if(bulk_, same) > 0 || was_sending;
}

void WebSocketSession::hang_up() {
  {
    // 잠금 안에서 내린다: writer 가 queue_mutex_ 를 쥐고 술어 (alive · 큐) 를 본 뒤 잠들기 전에
    // 내리고 알리면 그 알림을 놓치고 영원히 기다린다 (그러면 아래 join 이 끝나지 않는다).
    std::lock_guard<std::mutex> lock(queue_mutex_);
    alive_.store(false);
  }
  queue_cv_.notify_all();
  connection_->shutdown();
}

void WebSocketSession::stop() {
  hang_up();
  // 이미 다른 경로에서 alive=false가 됐어도 writer는 반드시 join한다.
  // (join하지 않은 std::thread가 소멸하면 std::terminate)
  if (writer_.joinable() && writer_.get_id() != std::this_thread::get_id()) {
    writer_.join();
  }
}

void WebSocketSession::write_loop() {
  while (alive_.load()) {
    std::vector<Item> batch;
    Item part;
    std::size_t offset = 0;
    std::uint32_t number = 0;
    {
      std::unique_lock<std::mutex> lock(queue_mutex_);
      const auto idle = [this] { return queue_.empty() && bulk_.empty() && !sending_.frame; };
      queue_cv_.wait(lock, [&] { return !alive_.load() || !idle(); });
      if (!alive_.load() && idle()) {
        return;
      }
      while (!queue_.empty() && batch.size() < 32) {
        batch.push_back(std::move(queue_.front()));
        queue_.pop_front();
      }
      if (!sending_.frame && !bulk_.empty()) {
        sending_ = std::move(bulk_.front());
        bulk_.pop_front();
        sent_ = 0, ++part_number_;
      }
      if (sending_.frame) {
        part = sending_, offset = sent_, number = part_number_;
        sent_ += kWebPartSize;
        if (sent_ >= sending_.frame->size()) {
          replaced_.erase(sending_.key);
          sending_ = {};
        }
      }
    }
    bool ok = true;
    for (const auto& item : batch) ok = ok && websocket_send_frame(*connection_, item.opcode, *item.frame);
    if (ok && part.frame) {
      const std::size_t total = part.frame->size(), size = std::min(kWebPartSize, total - offset);
      std::vector<std::uint8_t> body{kWebPart};
      body.reserve(13 + size);
      for (const std::size_t value : {std::size_t{number}, offset, total})
        for (int i = 0; i < 4; ++i) body.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
      body.insert(body.end(), part.frame->begin() + static_cast<std::ptrdiff_t>(offset), part.frame->begin() + static_cast<std::ptrdiff_t>(offset + size));
      ok = websocket_send_frame(*connection_, kBinary, body);
    }
    if (!ok) {
      alive_.store(false);
      connection_->shutdown();
      return;
    }
  }
}

}  // namespace srf_viz::web
