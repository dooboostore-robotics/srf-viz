#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace srf_viz::web {

class TlsContext;

// 켠 터미널에 보일 글: PIN, 다른 기기에서 열 주소, 인증서를 받을 곳과 그 지문
// addresses: 다른 기기가 이 PC 를 부르는 이름과 IP (비면 이 PC 에서만 열린다). tls 가 있으면 인증서에 있는 것만 보인다: 나머지는 브라우저가 막는다
[[nodiscard]] std::string pin_notice(const std::string& pin, std::vector<std::string> addresses, std::uint16_t port, const TlsContext* tls);

}  // namespace srf_viz::web
