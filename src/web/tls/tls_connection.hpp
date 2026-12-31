#pragma once

#include <openssl/ssl.h>

#include <mutex>

#include "web/connection/connection.hpp"
#include "web/tls/socket_bio.hpp"

namespace srf_viz::web {

// SSL 하나를 읽는 스레드와 쓰는 스레드가 함께 쓴다: OpenSSL 을 부르는 동안만 잠그고 (소켓은 막히지 않는다), 기다리는 것은 잠그지 않은 채로
class TlsConnection final : public Connection {
 public:
  TlsConnection(std::shared_ptr<Socket> socket, SSL_CTX& context);
  ~TlsConnection() override;

  [[nodiscard]] bool handshake(Socket::Time deadline);
  [[nodiscard]] std::size_t receive(std::uint8_t* buffer, std::size_t size) override;
  bool send(const std::uint8_t* data, std::size_t size) override;
  [[nodiscard]] bool secure() const override { return true; }

 private:
  // step: OpenSSL 부르기 하나 (1 = 됐다). 더 읽거나 써야 한다고 하면 소켓을 기다렸다가 같은 인자로 다시
  template <typename Step>
  bool until_done(Socket::Time deadline, Step step);

  std::mutex mutex_;  // bio_ · ssl_
  SocketBio bio_;
  SSL* const ssl_;
};

}  // namespace srf_viz::web
