#include "web/connection/plain_connection.hpp"

#include <poll.h>

#include <cerrno>

namespace srf_viz::web {

std::size_t PlainConnection::receive(std::uint8_t* buffer, std::size_t size) {
  while (true) {
    const ssize_t received = socket_->receive(buffer, size);
    if (received >= 0) return static_cast<std::size_t>(received);
    if ((errno != EAGAIN && errno != EWOULDBLOCK) || !socket_->wait(POLLIN, receive_until_)) return 0;
  }
}

bool PlainConnection::send(const std::uint8_t* data, std::size_t size) {
  while (size > 0) {
    const ssize_t sent = socket_->send(data, size);
    if (sent >= 0) {
      data += sent, size -= static_cast<std::size_t>(sent);
    } else if ((errno != EAGAIN && errno != EWOULDBLOCK) || !socket_->wait(POLLOUT, Socket::kForever)) {
      return false;
    }
  }
  return true;
}

}  // namespace srf_viz::web
