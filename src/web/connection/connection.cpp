#include "web/connection/connection.hpp"

namespace srf_viz::web {

bool Connection::receive_all(std::uint8_t* buffer, std::size_t size) {
  while (size > 0) {
    const std::size_t received = receive(buffer, size);
    if (received == 0) return false;
    buffer += received, size -= received;
  }
  return true;
}

}  // namespace srf_viz::web
