#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace srf_viz::web {

class Connection;

// 브라우저 하나와 붙어 있는 WebSocket 하나: 나뉘어 온 것을 이어 받고, 보낼 것을 줄 세워 자기 스레드로 보낸다. 무엇이 오가는지는 모른다.
class WebSocketSession {
 public:
  static constexpr std::uint8_t kText = 0x1, kBinary = 0x2;
  using Bytes = std::vector<std::uint8_t>;
  struct Message {
    std::uint8_t opcode = 0;
    Bytes payload;
  };
  // 바이너리 하나를 줄에 세우는 법
  struct Delivery {
    std::string key;                // 같은 것끼리의 이름
    bool keep = false;              // 큐가 밀려도 먼저 버리지 않는다
    bool newest = false;            // 같은 key 의 기다리던 (보내던) 옛 것을 이것이 대신한다
    bool replaces_waiting = false;  // 같은 key 가 줄에 있으면 그 자리에서 바꾼다 (지연 누적 방지)
  };

  // joins_parts: 조각을 합칠 줄 아는 화면 (/ws?parts=1). 옛 app.js 를 띄워 둔 탭에는 전처럼 통째로 보낸다
  WebSocketSession(std::shared_ptr<Connection> connection, bool joins_parts);
  ~WebSocketSession();
  WebSocketSession(const WebSocketSession&) = delete;
  WebSocketSession& operator=(const WebSocketSession&) = delete;

  [[nodiscard]] bool alive() const { return alive_.load(); }
  [[nodiscard]] bool joins_parts() const { return joins_parts_; }

  // 글 또는 바이너리 하나가 다 올 때까지. nullopt = 끝났다. 한 스레드에서만 부른다
  std::optional<Message> receive();
  void send_text(const std::string& text);  // 큐가 밀려도 먼저 버리지 않는다
  void send_binary(std::shared_ptr<const Bytes> frame, Delivery delivery);
  // key 의 기다리던 · 보내던 것을 버린다. 있었으면 true
  bool drop(const std::string& key);
  void stop();

 private:
  struct Item {
    std::uint8_t opcode = kBinary;
    std::string key;
    std::shared_ptr<const Bytes> frame;
    bool keep = false;
  };
  void enqueue(std::uint8_t opcode, std::shared_ptr<const Bytes> frame, Delivery delivery);
  void write_loop();

  const std::shared_ptr<Connection> connection_;
  const bool joins_parts_;
  std::atomic<bool> alive_{true};
  std::uint8_t split_opcode_ = 0;  // 나뉘어 오는 중인 메시지 (0 = 없다)
  Bytes split_;

  std::mutex queue_mutex_;
  std::condition_variable queue_cv_;
  std::deque<Item> queue_, bulk_;  // bulk: 큰 것 (조각으로)
  Item sending_;                   // 조각으로 보내는 중인 것
  std::size_t sent_ = 0;
  std::uint32_t part_number_ = 0;
  std::set<std::string> replaced_;
  std::thread writer_;  // 마지막: 위의 것을 다 만든 뒤에 돈다
};

}  // namespace srf_viz::web
