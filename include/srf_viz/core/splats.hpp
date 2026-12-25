#pragma once
// 불러온 지도의 가우시안 스플랫 (map_splats_loaded: 3DGS .ply 의 칸 그대로인 PointCloud2) 을 CPU 로 그린다 (Qt 3D 는 OpenGL 없이 그린다). 웹 artifacts/web/src/draw/splats3d.ts 와 같은 식.
//   식과 상수는 srf-point-cloud-reconstruction 의 src/splat_math.inl 과 같다 (배운 그림과 같은 그림이 나와야 한다): 하나를 고치면 셋 다.
#include <cstddef>
#include <optional>
#include <vector>

#include "srf_engine/msgs.hpp"
#include "srf_viz/core/point_boxes.hpp"

namespace srf_viz::core {

struct Splats {
  int rest = 0;               // 색마다 나머지 계수의 수 (0 · 3 · 8 · 15)
  std::vector<float> values;  // 스플랫마다 stride 개: 자리 3 · 회전 x 크기 9 · 불투명도 · 기본색 3 · 나머지 계수 (r · g · b)
  [[nodiscard]] std::size_t stride() const { return 16 + 3 * static_cast<std::size_t>(rest); }
  [[nodiscard]] std::size_t count() const { return values.size() / stride(); }
  // 화소를 덮은 만큼의 불투명도로 (색은 알파를 곱한 것) canvas 에 넣는다. step: 한 칸의 화소 (2 = 가로세로 반으로 줄여 그려 키운다 — 끄는 동안)
  void draw(const ScreenMatrix& screen, PointCanvas& canvas, int step = 1) const;
};

// 스플랫의 칸이 아니면 nullopt. 빈 메시지 (스플랫이 없는 지도) 면 0 개
[[nodiscard]] std::optional<Splats> decode_splats(const srf_engine::msgs::PointCloud2& cloud);

}  // namespace srf_viz::core
