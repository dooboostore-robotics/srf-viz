#pragma once
// 나무 (TF · App 연결) 를 지하철 노선도처럼: 가장 깊은 줄기는 한 노선으로 곧게 내려가고 (깊어도 오른쪽으로 밀리지 않는다), 곁가지만 새 노선으로 갈라진다.
//   ● map            자기 노선의 역 ●, 갈라지는 곳 ├─●. 한 줄에 역 하나
//   ● odom
//   ├─● base_scan
//   ● wheel
#include <string>
#include <vector>

#include "srf_viz/core/tone.hpp"

namespace srf_viz::core {

struct RouteStop {
  std::string id;
  std::string parent;  // "" 이거나 목록에 없으면 노선의 처음
  std::string label;
  std::string note{};            // 나이 · 지연 (오른쪽)
  Tone tone = Tone::Normal;      // Dim = 안 들린다 (역이 ○)
};

struct RouteRow {
  struct Rail {
    const char* glyph;  // 한 칸
    int line;           // 노선 번호 (색), 0 부터
  };
  std::vector<Rail> rails;  // 왼쪽부터 한 칸씩 (빈칸 포함)
  RouteStop stop;
};

// 고리 (잘못된 TF) 가 있어도 끝난다: 고리 안의 역은 처음으로 여긴 하나에서 한 번씩만 나온다
[[nodiscard]] std::vector<RouteRow> route_rows(const std::vector<RouteStop>& stops);

}  // namespace srf_viz::core
