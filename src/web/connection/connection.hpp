#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>

#include "web/connection/socket.hpp"

namespace srf_viz::web {

// 손님 하나와의 연결. 쓰는 쪽은 평문인지 TLS 인지 모른다.
// 읽는 스레드 하나와 쓰는 스레드 하나가 함께 쓸 수 있고, 한쪽이 막혀도 다른 쪽은 간다. shutdown() 은 어디서나
class Connection {
 public:
  virtual ~Connection() = default;
  Connection(const Connection&) = delete;
  Connection& operator=(const Connection&) = delete;

  // 온 만큼 (size 까지). 0 = 끊겼거나, 마감까지 아무것도 안 왔다
  [[nodiscard]] virtual std::size_t receive(std::uint8_t* buffer, std::size_t size) = 0;
  [[nodiscard]] bool receive_all(std::uint8_t* buffer, std::size_t size);
  // 모두 보낼 때까지. false = 끊겼다
  virtual bool send(const std::uint8_t* data, std::size_t size) = 0;
  [[nodiscard]] virtual bool secure() const = 0;

  void receive_until(Socket::Time deadline) { receive_until_ = deadline; }  // 처음에는 끝없이. 읽는 스레드에서만
  void shutdown() { socket_->shutdown(); }

 protected:
  explicit Connection(std::shared_ptr<Socket> socket) : socket_(std::move(socket)) {}

  const std::shared_ptr<Socket> socket_;
  Socket::Time receive_until_ = Socket::kForever;
};

}  // namespace srf_viz::web
