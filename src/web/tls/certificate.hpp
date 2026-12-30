#pragma once

#include <openssl/evp.h>
#include <openssl/x509.h>

#include <memory>
#include <string>
#include <vector>

namespace srf_viz::web {

// 이제 막 만든 인증서 하나와 그 열쇠 (EC P-256). 메모리에만 있다
class Certificate {
 public:
  // 자기가 서명한 발급자. names 밖의 이름으로는 서명해도 소용없다 (name constraints)
  static Certificate authority(const std::string& title, const std::vector<std::string>& names);
  // 발급자가 서명한 서버 인증서
  static Certificate server(const std::string& title, const std::vector<std::string>& names, const Certificate& issuer);

  [[nodiscard]] X509* certificate() const { return certificate_.get(); }
  [[nodiscard]] EVP_PKEY* key() const { return key_.get(); }
  [[nodiscard]] static std::string fingerprint(const X509* certificate);  // SHA-256, "AB:CD:…"

 private:
  explicit Certificate(const std::string& title);
  void extend(int kind, const std::string& value, const Certificate& issuer);
  void sign(const Certificate& issuer);

  std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> key_;
  std::unique_ptr<X509, decltype(&X509_free)> certificate_;
};

}  // namespace srf_viz::web
