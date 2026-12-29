// 점 → 상자: 칸 크기 찾기 · 드러난 면 고르기 · 칠하기 · 점 풀기. 웹 쪽 (src/web/front/src/draw/point_boxes.ts) 은 tests/test_point_boxes.mjs 가 같은 답을 본다.
#include <cmath>
#include <cstring>

#include "srf_viz/core/point_boxes.hpp"
#include "support/check.hpp"

using namespace srf_viz::core;

namespace {

void add(ColorPoints& points, double x, double y, double z, std::uint32_t rgb = 0x808080) {
  points.xyz.insert(points.xyz.end(), {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)});
  points.rgb.push_back(rgb);
}

// 칸 step 의 바닥 40 × 40 (점은 칸 안에서 조금씩 어긋난다)
ColorPoints floor_points(double step) {
  ColorPoints points;
  for (int x = -20; x < 20; ++x)
    for (int y = -20; y < 20; ++y) add(points, (x + 0.5 + 0.3 * std::sin(x * 7 + y)) * step, (y + 0.5 + 0.3 * std::cos(x + y * 5)) * step, 0.4 * step);
  return points;
}

std::uint32_t color_at(PointCanvas& canvas, int x, int y) { return static_cast<std::uint32_t>(canvas.pixels[static_cast<std::size_t>(y * canvas.width + x)].load()) & 0xffffffU; }

}  // namespace

TEST(point_boxes_find_the_cell_size) {
  for (const double step : {0.005, 0.02, 0.03, 0.05}) CHECK(std::abs(point_boxes(floor_points(step)).size - step) < 1e-9);
  auto doubled = floor_points(0.03);  // 재구성처럼 한 표면 점이 1 mm 옆에 또 있어도
  const auto one = floor_points(0.03);
  for (std::size_t i = 0; i < one.count(); ++i) add(doubled, one.xyz[i * 3], one.xyz[i * 3 + 1], one.xyz[i * 3 + 2] + 0.001);
  CHECK(std::abs(point_boxes(doubled).size - 0.03) < 1e-9);
}

TEST(point_boxes_keep_only_outer_faces) {
  ColorPoints points;
  for (int x = 0; x < 3; ++x)
    for (int y = 0; y < 3; ++y)
      for (int z = 0; z < 3; ++z) add(points, (x - 1) * 0.1 + 0.05, (y - 1) * 0.1 + 0.05, (z - 1) * 0.1 + 0.05);
  CHECK(point_boxes(points, 0.1).faces.size() == 54);  // 3 × 3 × 3 의 겉면만, 가운데 칸은 없다

  ColorPoints two;
  add(two, 0.01, 0.01, 0.01, 0x100000), add(two, 0.02, 0.02, 0.02, 0x300000);  // 같은 칸 → 평균 색
  add(two, std::nan(""), 0.0, 0.0);
  const auto one = point_boxes(two, 0.1);
  CHECK(one.faces.size() == 6 && (one.faces[0].rgb & 0xffffff) == 0x200000);
  CHECK(point_boxes({}, 0.0).faces.empty());
}

TEST(point_boxes_keep_only_cells_with_enough_points) {
  ColorPoints points;
  add(points, -0.35, 0, 0, 0xff0000), add(points, 0.01, 0.01, 0.01, 0x100000), add(points, 0.02, 0.02, 0.02, 0x300000), add(points, 0.15, 0.01, 0.01, 0xff0000), add(points, 0.95, 0, 0, 0xff0000);
  const auto two = point_boxes(points, 0.1, 2);
  CHECK(two.faces.size() == 6 && (two.faces[0].rgb & 0xffffff) == 0x200000 && two.faces[0].cell == (std::array<std::int32_t, 3>{0, 0, 0}));  // 뺀 칸의 색이 섞이지 않는다
  CHECK(point_boxes(points, 0.1, 3).faces.empty());
}

TEST(point_boxes_are_the_same_as_on_the_web) {
  std::uint32_t seed = 1;
  const auto random = [&seed] { return (seed = seed * 1103515245U + 12345U) >> 16; };
  ColorPoints points;
  for (int i = 0; i < 20000; ++i) {
    const double x = random() / 32768.0 - 1, y = random() / 32768.0 - 1, z = random() / 131072.0 - 0.25;
    const std::uint32_t r = random() & 255U, g = random() & 255U, b = random() & 255U;
    add(points, x, y, z, (r << 16) | (g << 8) | b);
  }
  const auto same = [&](double size, std::size_t min_points, std::size_t count, std::uint32_t digest) {  // 숫자는 tests/test_point_boxes.mjs 와 같다
    const auto boxes = point_boxes(points, size, min_points);
    std::uint32_t hash = 2166136261U;
    const auto take = [&hash](std::uint32_t v) { hash = (hash ^ v) * 16777619U; };
    for (const auto& face : boxes.faces) {
      for (const auto c : face.cell) take(static_cast<std::uint32_t>(c));
      take((face.rgb >> 16) & 255U), take((face.rgb >> 8) & 255U), take(face.rgb & 255U), take(face.rgb >> 24);
    }
    return boxes.faces.size() == count && hash == digest;
  };
  CHECK(same(0.05, 1, 22168, 1155353276U));
  CHECK(same(0.05, 3, 11132, 2962723497U));
  CHECK(same(0.1, 1, 1300, 675152755U));
  CHECK(same(0.1, 20, 18, 738498846U));
  CHECK(same(0.0, 2, 22662, 3745245415U));
}

TEST(point_boxes_grow_when_there_are_too_many) {
  ColorPoints points;
  for (int i = 0; i < 600000; ++i) add(points, (i % 1000) * 0.02, (i / 1000) * 0.02, 0.0);  // 서로 떨어진 60 만 칸 → 면 360 만
  const auto boxes = point_boxes(points, 0.01);
  CHECK(boxes.size > 0.015 && !boxes.faces.empty() && boxes.faces.size() <= kMaxBoxFaces);
  add(points, 9e4, 9e4, 9e4);  // 멀리 튄 점 하나
  CHECK(point_boxes(points, 0.005).faces.size() <= kMaxBoxFaces);
}

TEST(point_boxes_draw_without_gaps_nearest_first) {
  auto points = floor_points(0.03);
  add(points, 0.015, 0.015, 0.315, 0x0000ff);
  const auto boxes = point_boxes(points, 0.03);
  // 높이 1 m 에서 내려다본다: 픽셀 = 50 + 200 x / 거리, 거리 = 1 − z
  const ScreenMatrix from_above{{{200, 0, -50, 50}, {0, -200, -50, 50}, {0, 0, -1, 1}}};
  PointCanvas canvas(100, 100);
  draw_boxes(boxes, from_above, canvas);
  std::size_t empty = 0;
  for (auto& pixel : canvas.pixels) empty += pixel.load() == 0 ? 1 : 0;
  CHECK(empty == 0);                               // 1.2 m 바닥이 0.5 m 화면을 다 덮는다
  CHECK(color_at(canvas, 54, 45) == 0x0000ff);     // 앞의 상자 윗면 (밝기 100 %)
  CHECK(color_at(canvas, 10, 90) == 0x808080 && color_at(canvas, 56, 90) == 0x808080);
  // Voxels 의 테두리: 칸 한가운데는 그대로, 칸과 칸 사이 (칸 = 6.2 px, x = 0.03 m 는 픽셀 56.2) 는 35 % 어둡다
  PointCanvas rimmed(100, 100);
  draw_boxes(boxes, from_above, rimmed, true);
  CHECK(color_at(rimmed, 10, 90) == 0x808080 && color_at(rimmed, 56, 90) == 0x535353);
  // 높이 4 m 에서는 칸이 1.5 px: 테두리 없이 (그리면 지도가 통째로 어두워진다)
  const ScreenMatrix far_above{{{200, 0, -50, 200}, {0, -200, -50, 200}, {0, 0, -1, 4}}};
  PointCanvas small(100, 100);
  draw_boxes(boxes, far_above, small, true);
  CHECK(color_at(small, 40, 40) == 0x808080 && color_at(small, 41, 41) == 0x808080 && color_at(small, 42, 42) == 0x808080);
}

TEST(decode_points_splits_marked_points) {
  srf_engine::msgs::PointCloud2 cloud;
  cloud.width = 2;
  cloud.point_step = 16;
  cloud.fields = {{"x", 0, 7, 1}, {"y", 4, 7, 1}, {"z", 8, 7, 1}, {"rgb", 12, 6, 1}};
  cloud.data.resize(32);
  const float xyz[2][3] = {{1, 2, 3}, {4, 5, 6}};
  const std::uint32_t rgb[2] = {0x00112233, 0x01445566};  // 두 번째는 맨 위 바이트 = 불러온 점
  for (int i = 0; i < 2; ++i) {
    std::memcpy(cloud.data.data() + i * 16, xyz[i], 12);
    std::memcpy(cloud.data.data() + i * 16 + 12, &rgb[i], 4);
  }
  const auto parts = decode_points(cloud);
  CHECK(parts.has_value());
  CHECK((*parts)[0].count() == 1 && (*parts)[1].count() == 1);
  CHECK((*parts)[1].xyz[2] == 6.0F && (*parts)[1].rgb[0] == 0x445566);
  cloud.data.resize(10);
  CHECK(!decode_points(cloud).has_value());
}

TEST(points_are_squares_that_grow_when_they_are_near) {
  ColorPoints points;
  add(points, 0.0, 0.0, 1.0, 0xff0000), add(points, 1.0, 0.0, 4.0, 0x00ff00), add(points, 0.0, 0.0, 2.0, 0x0000ff), add(points, 0.0, 0.0, -1.0), add(points, NAN, NAN, NAN);
  const ScreenMatrix screen{{{100.0, 0.0, 50.0, 0.0}, {0.0, 100.0, 50.0, 0.0}, {0.0, 0.0, 1.0, 0.0}}};  // looks along z
  const auto count = [&](std::uint32_t rgb, double scale, std::size_t stride) {
    PointCanvas canvas(100, 100);
    draw_points(points, screen, canvas, {}, scale, stride);
    int pixels = 0;
    for (int y = 0; y < 100; ++y)
      for (int x = 0; x < 100; ++x) pixels += color_at(canvas, x, y) == rgb ? 1 : 0;
    return pixels;
  };
  CHECK(count(0xff0000, 1.0, 1) == 24 * 24);  // 24 px at 1 m
  CHECK(count(0x00ff00, 1.0, 1) == 6 * 6);    // at 4 m
  CHECK(count(0x0000ff, 1.0, 1) == 0);        // behind the first
  CHECK(count(0xff0000, 0.5, 1) == 12 * 12);
  CHECK(count(0x00ff00, 1.0, 2) == 0);        // every other one
}
