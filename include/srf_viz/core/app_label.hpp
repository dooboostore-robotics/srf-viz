#pragma once
// App 을 보이는 꼴 하나 (화면 셋 · 모든 목록 · 이름표): "이름#id" — 만드는 곳은 엔진의 app_tag 하나다. id (16 진 16 자리 글) 를 모르면 이름만.
//   이름 = App 의 네트워크 이름 (= 호스트 이름 = artifacts/<이름> 폴더) — 바꾸지 않는다 (별칭 없음)
#include <cstdlib>
#include <string>
#include <string_view>

#include "srf_engine/net/message_origin.hpp"

namespace srf_viz::core {

[[nodiscard]] inline std::string app_label(std::string_view name, std::string_view id) {
  return srf_engine::net::app_tag(name, std::strtoull(std::string(id).c_str(), nullptr, 16));
}

}  // namespace srf_viz::core
