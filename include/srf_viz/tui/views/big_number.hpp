#pragma once
// 큰 숫자 (세 줄, 반 블록): 멀리서도 읽는 값 하나. 숫자 · . - % : 만 (다른 글자는 빈칸). 단위 · 이름은 부르는 쪽이 옆에 글로 둔다.
#include <string_view>

#include "srf_viz/tui/style.hpp"

namespace srf_viz::tui {

inline constexpr int kBigRows = 3;
[[nodiscard]] int big_number_width(std::string_view text);
[[nodiscard]] ftxui::Element big_number(std::string_view text, core::Tone tone = core::Tone::Normal);

}  // namespace srf_viz::tui
