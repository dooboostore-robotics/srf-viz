#pragma once

#include <string>
#include <utility>
#include <vector>

namespace srf_viz::web {

// HTTPS 에 쓰는 파일 셋이 든 폴더
class CertificateFolder {
 public:
  explicit CertificateFolder(std::string path) : path_(std::move(path)) {}

  [[nodiscard]] std::string server_key() const { return path_ + "/server.key"; }    // 비밀. 0600
  [[nodiscard]] std::string server() const { return path_ + "/server.crt"; }
  [[nodiscard]] std::string authority() const { return path_ + "/authority.crt"; }  // 휴대폰에 설치하는 것 (공개)

  // 폴더 (0700) 를 새로 만들고 셋을 쓴다. 이미 있으면 손대지 않고 오류. names: 이 PC 의 이름 · localhost 에 더할 이름이나 IP
  // 발급자의 열쇠는 메모리에서 한 번 서명하고 버린다: 이 발급자를 믿는 휴대폰에게 다른 인증서를 만들어 줄 수 있는 것이 아무 데도 남지 않는다
  // → 발급자 인증서의 SHA-256 지문 (휴대폰에서 견줄 것)
  std::string make(const std::vector<std::string>& names) const;

 private:
  std::string path_;
};

}  // namespace srf_viz::web
