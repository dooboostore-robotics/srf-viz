#pragma once

#include <memory>
#include <string>

#include "web/connection/connection.hpp"

struct ssl_ctx_st;  // OpenSSL 의 SSL_CTX: 이 헤더는 OpenSSL 없이도 읽힌다

namespace srf_viz::web {

// 서버의 인증서와 열쇠로 손님과 악수한다 (TLS 1.2 이상)
class TlsContext {
 public:
  // folder: CertificateFolder 가 만든 것. 못 읽거나 OpenSSL 없이 빌드했으면 i18n::Error
  explicit TlsContext(const std::string& folder);

  // 악수까지 끝낸 연결. TLS 로 말하지 않는 손님은 평문 연결 그대로 (secure() 가 거짓), 제한 시간 안에 안 끝내면 nullptr
  [[nodiscard]] std::unique_ptr<Connection> accept(std::shared_ptr<Socket> socket) const;
  // 발급자의 인증서 (DER). 읽은 인증서를 다시 쓴 것이라 파일에 다른 것이 섞여 있어도 나가지 않는다
  [[nodiscard]] const std::string& authority() const { return authority_; }
  // 이 주소로 열면 브라우저가 이 인증서를 받아들이는가
  [[nodiscard]] bool covers_ip(const std::string& address) const;

 private:
  std::shared_ptr<ssl_ctx_st> context_;
  std::string authority_;
};

}  // namespace srf_viz::web
