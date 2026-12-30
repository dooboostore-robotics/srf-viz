#pragma once

#include "web/connection/connection.hpp"

namespace srf_viz::web {

class PlainConnection final : public Connection {
 public:
  explicit PlainConnection(std::shared_ptr<Socket> socket) : Connection(std::move(socket)) {}

  [[nodiscard]] std::size_t receive(std::uint8_t* buffer, std::size_t size) override;
  bool send(const std::uint8_t* data, std::size_t size) override;
  [[nodiscard]] bool secure() const override { return false; }
};

}  // namespace srf_viz::web
