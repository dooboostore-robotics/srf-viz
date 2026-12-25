#pragma once
// 줄로 늘어놓는 그림들: 할 일 목록 · 걸러지는 목록 · 노선도. 규칙과 값은 core (TaskStep · FilterList · route_rows), 여기는 그리기만.
#include <chrono>
#include <vector>

#include "srf_viz/core/presentation/filter_list.hpp"
#include "srf_viz/core/presentation/route_map.hpp"
#include "srf_viz/core/presentation/task_step.hpp"
#include "srf_viz/tui/style.hpp"

namespace srf_viz::tui {

//  ✓ 붙기 ········ 0.3 s
//  ◐ 첫 지도 ····· 1.2 s     (하는 중만 돈다)
//  · 저장
[[nodiscard]] ftxui::Element task_list(const std::vector<core::TaskStep>& steps, int width, std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now());

//  / cam▏                12/71
//  ❯ camera/color/image_raw        맞은 글자는 굵게 · 밑줄
// empty = 맞는 것이 없을 때, hint = 아직 아무것도 안 쳤을 때의 글
[[nodiscard]] ftxui::Element filter_list(const core::FilterList& list, int width, int height, bool focused, const std::string& hint, const std::string& empty);

// 노선마다 다른 색, 역 이름 · 오른쪽에 덧글. 넘치면 끝에 "… +N"
[[nodiscard]] ftxui::Element route_map(const std::vector<core::RouteStop>& stops, int width, int height);

}  // namespace srf_viz::tui
