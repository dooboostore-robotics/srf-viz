#pragma once
// 불러온 지도의 면에 남은 구멍을 보는 쪽에서 메운다 (파일도 로봇도 그대로): 경계 고리 가운데 담는 공의 지름이 diameter 보다 작은 것을 넓이가 가장 작은 삼각형들로 덮는다.
//   규칙은 srf-point-cloud-reconstruction 의 fill_holes 와 같다 (그 라이브러리에 기대지 않으려고 옮겨 적었다). 웹 artifacts/web/src/draw/hole_fill.ts 와는 차례까지 같다: 같은 입력이면 같은 삼각형.
#include <cstddef>
#include <cstdint>
#include <vector>

#include "srf_viz/core/block_mesh.hpp"

namespace srf_viz::core {

struct HolePatch {
  std::size_t holes = 0;           // 메운 구멍의 수
  std::size_t edges = 0;           // 경계 모서리 (짝이 되는 반대 방향이 없는 것) 의 수
  std::size_t welded = 0;          // 이어 붙인 뒤의 꼭짓점 수
  std::vector<MeshVertex> vertices;  // 메운 삼각형의 것만: 색 · 법선은 구멍 가의 것, loaded · filled
  std::vector<std::uint32_t> triangles;
};

// 블록마다 따로 온 같은 꼭짓점 (전송이 자리를 0.015 mm 까지 흔든다) 은 이어 붙인 뒤에 구멍을 찾는다. 오래 걸린다 (삼각형 백만 개에 1 초쯤): 작업 스레드에서
[[nodiscard]] HolePatch fill_holes(const std::vector<MeshVertex>& vertices, const std::vector<std::uint32_t>& triangles, double diameter);

}  // namespace srf_viz::core
