#pragma once

#include <filesystem>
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

  // 악수까지 끝낸 연결. TLS 로 말하지 않는 손님은 평문 연결 그대로 (secure() 가 거짓), 마감까지 안 끝내면 nullptr
  [[nodiscard]] std::unique_ptr<Connection> accept(std::shared_ptr<Socket> socket, Socket::Time deadline) const;
  // 발급자의 인증서 (DER). 읽은 인증서를 다시 쓴 것이라 파일에 다른 것이 섞여 있어도 나가지 않는다
  [[nodiscard]] const std::string& authority() const { return authority_; }
  [[nodiscard]] const std::string& fingerprint() const { return fingerprint_; }  // 그것의 SHA-256
  // 이 이름이나 IP 로 열면 브라우저가 이 인증서를 받아들이는가
  [[nodiscard]] bool covers(const std::string& name) const;
  // 열쇠가 든 진짜 폴더 (링크를 푼 것). 웹으로 내주면 안 된다
  [[nodiscard]] const std::filesystem::path& key_folder() const { return key_folder_; }

 private:
  std::shared_ptr<ssl_ctx_st> context_;
  std::string authority_, fingerprint_;
  std::filesystem::path key_folder_;
};

}  // namespace srf_viz::web
