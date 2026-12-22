#pragma once
// Apps 화면 글 꼴 (화면 셋이 같은 글을 쓴다): 바이트 · rtt · 나이.
#include <string>

namespace srf_viz::core {

class AppsFormat {
 public:
  // "1.2M" · "340K" · "12B" (1024 기준)
  [[nodiscard]] static std::string bytes(double bytes);
  // "0.4ms" · "12ms" · "rtt -"
  [[nodiscard]] static std::string rtt(double rtt_ms);
  // "방금" · "12초 전"
  [[nodiscard]] static std::string age(double seconds);
};

}  // namespace srf_viz::core
