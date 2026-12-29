#pragma once
// 색 점들을 상자로 (Style 'Boxes' · 'Voxels'): 점 → 칸 (floor(좌표 / 칸)) → 밖에 드러난 면만 (이웃 칸과 맞닿은 면은 뺀다).
// 상자는 점 자리가 아니라 칸에 맞춰 두어 서로 빈틈없이 붙는다. 웹 src/web/front/src/draw/point_boxes.ts 와 같은 규칙.
#include <array>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "srf_engine/msgs.hpp"

namespace srf_viz::core {

struct ColorPoints {
  std::vector<float> xyz;          // 점마다 3개
  std::vector<std::uint32_t> rgb;  // 0xRRGGBB
  [[nodiscard]] std::size_t count() const { return rgb.size(); }
};

// PointCloud2 (x y z [rgb]) → [0] 보통 점, [1] 표시된 점 (rgb 맨 위 바이트가 0 이 아님 — 재구성 노드가 불러온 지도의 점에 적는다). 모양이 맞지 않으면 nullopt.
// 웹 points3d.js 의 decodeCloud 와 같다
[[nodiscard]] std::optional<std::array<ColorPoints, 2>> decode_points(const srf_engine::msgs::PointCloud2& cloud);

struct PointBoxes {
  struct Face {
    std::array<std::int32_t, 3> cell;
    std::uint32_t rgb;  // 0xSSRRGGBB — 칸 점들의 평균 색, SS = 면 (0..5 = -x +x -y +y -z +z)
  };
  double size = 0.0;  // 칸 = 상자 한 변 (m)
  std::vector<Face> faces;
};

inline constexpr double kMinBoxSize = 0.005;
inline constexpr std::size_t kMaxBoxFaces = 3000000;  // 넘으면 칸을 두 배씩 키운다 (굵어져도 빈틈없이, 화면은 멈추지 않게)

// size 0 = 자동: 메시지에 칸 크기가 없어 점에서 찾는다 (point_boxes.cpp). min_points: 점이 이만큼 든 칸만 (홀로 뜬 잡음을 거른다)
[[nodiscard]] PointBoxes point_boxes(const ColorPoints& points, double size = 0.0, std::size_t min_points = 1);

// 그림: 픽셀마다 (1 / 거리) << 32 | 0xAARRGGBB — 큰 값이 가깝다. 0 = 빈 자리. 스레드 여럿이 같이 칠한다
struct PointCanvas {
  PointCanvas(int w, int h) : width(w), height(h), pixels(static_cast<std::size_t>(w) * static_cast<std::size_t>(h)) {}
  void put(int x, int y, float near, std::uint32_t argb) {  // near = 1 / 거리 (> 0)
    auto& pixel = pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)];
    const std::uint64_t value = (static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(near)) << 32) | argb;
    std::uint64_t old = pixel.load(std::memory_order_relaxed);
    while (value > old && !pixel.compare_exchange_weak(old, value, std::memory_order_relaxed)) {}
  }
  int width, height;
  std::vector<std::atomic<std::uint64_t>> pixels;
};
// 지도 좌표 → 화면, 줄마다 x y z 1 의 계수: 픽셀 = (X / W, Y / W), W = 카메라부터의 거리
using ScreenMatrix = std::array<std::array<double, 4>, 3>;
// 상자를 CPU 로 칠한다 (Qt 3D 는 OpenGL 없이 그린다). 면마다 약한 음영. rims: 칸마다 테두리도 (화면에서 3 px 보다 좁은 면은 없이, 6 px 부터 다)
void draw_boxes(const PointBoxes& boxes, const ScreenMatrix& screen, PointCanvas& canvas, bool rims = false);
// 점을 네모로: 한 변 = clamp(per_metre / 거리, least, most) × scale 픽셀 (웹 drawPoints 의 size 와 같다). stride: 몇 개마다 하나
struct PointSizes {
  float per_metre = 24.0F, least = 1.5F, most = 60.0F;  // 화면에서 2.5 cm 쯤: 2 cm 칸의 점끼리 맞닿아 면처럼 보인다
};
void draw_points(const ColorPoints& points, const ScreenMatrix& screen, PointCanvas& canvas, const PointSizes& sizes = {}, double scale = 1.0, std::size_t stride = 1);

}  // namespace srf_viz::core
