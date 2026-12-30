#pragma once

#include <sys/types.h>

#include <chrono>
#include <cstddef>

namespace srf_viz::web {

// 받은 TCP 소켓 하나. 멈춰 서는 곳은 wait 뿐이라 shutdown() 이 어느 스레드에서든 깨운다
class Socket {
 public:
  using Milliseconds = std::chrono::milliseconds;
  static constexpr Milliseconds kForever{-1};

  explicit Socket(int fd);  // 이제 이것이 닫는다
  ~Socket();
  Socket(const Socket&) = delete;
  Socket& operator=(const Socket&) = delete;

  // 지금 할 수 있는 만큼. 0 = 상대가 끝냈다, -1 = errno (EAGAIN 이면 wait 한 뒤 다시)
  ssize_t receive(void* buffer, std::size_t size);
  ssize_t peek(void* buffer, std::size_t size);
  ssize_t send(const void* data, std::size_t size);
  // POLLIN · POLLOUT 이 될 때까지. false = 그동안 안 됐다
  [[nodiscard]] bool wait(short events, Milliseconds limit) const;
  void shutdown();

 private:
  const int fd_;
};

}  // namespace srf_viz::web
