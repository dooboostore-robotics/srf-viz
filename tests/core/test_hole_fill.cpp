// 불러온 면에 남은 구멍 메우기: 웹 artifacts/web/src/draw/hole_fill.ts 와 같은 물음 · 같은 답 (tests/test_hole_fill.mjs)
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numeric>

#include "srf_viz/core/hole_fill.hpp"
#include "support/check.hpp"

using namespace srf_viz::core;

namespace {
constexpr int kSide = 60;
struct Sheet {
  std::vector<MeshVertex> vertices;
  std::vector<std::uint32_t> triangles;
};
// 1 cm 격자에 4 cm 구멍 · 20 cm 구멍 · 떨어진 조각. split: 블록처럼 넷으로 나눠 꼭짓점을 따로 두고 0.012 mm 까지 흔든다. fins: 작은 구멍의 네 귀에 세운 삼각형 · 있는 삼각형 하나를 뒤집어 한 번 더 (그 둘레를 또 덮으면 안 된다). rough: 높이를 2 cm 까지 흔든다
Sheet sheet(bool split, bool fins, bool rough) {
  std::uint32_t seed = 1;
  std::vector<double> lift(kSide * kSide);
  for (auto& v : lift) seed = seed * 1103515245U + 12345U, v = rough ? (seed >> 16) * 0.02 / 65536 : 0.0;
  Sheet out;
  std::map<std::array<int, 4>, std::uint32_t> known;
  const auto vertex = [&](int part, int x, int y, int up = 0) {
    const auto [found, fresh] = known.emplace(std::array<int, 4>{part, x, y, up}, static_cast<std::uint32_t>(out.vertices.size()));
    if (fresh)
      out.vertices.push_back({{static_cast<float>(x * 0.01 + part * 4e-6), static_cast<float>(y * 0.01 - part * 4e-6), static_cast<float>(0.5 + lift[static_cast<std::size_t>(y * kSide + x)] + up * 0.01 + part * 2e-6)}, {0, 0, 1}, 0x808080, true, false});
    return found->second;
  };
  for (int y = 0; y + 1 < kSide; ++y)
    for (int x = 0; x + 1 < kSide; ++x) {
      if ((x >= 5 && x < 9 && y >= 5 && y < 9) || (x >= 25 && x < 45 && y >= 25 && y < 45) || x == 50 || (x > 50 && y > 3)) continue;
      const int part = split ? (x >= 7 ? 1 : 0) + (y >= 7 ? 2 : 0) : 0;
      const auto a = vertex(part, x, y), b = vertex(part, x + 1, y), c = vertex(part, x + 1, y + 1), d = vertex(part, x, y + 1);
      out.triangles.insert(out.triangles.end(), {a, b, c, a, c, d});
    }
  if (fins)
    for (const int k : {0, 2, 1}) out.triangles.push_back(vertex(split ? 3 : 0, k == 0 ? 15 : 16, k == 2 ? 16 : 15));
  if (fins)
    for (const auto& [x, y, away] : {std::array<int, 3>{5, 5, -1}, {9, 5, 1}, {5, 9, -1}, {9, 9, 1}}) {
      const auto a = vertex(0, x + away, y), b = vertex(0, x, y), c = vertex(0, x, y, 1);
      out.triangles.insert(out.triangles.end(), {a, b, c});
    }
  return out;
}
}  // namespace

TEST(hole_fill_closes_only_small_holes_across_blocks_and_fins) {
  for (const bool split : {false, true})
    for (const bool fins : {false, true}) {
      const auto s = sheet(split, fins, false);
      const auto patch = fill_holes(s.vertices, s.triangles, 0.1);
      CHECK(patch.holes == 1 && patch.triangles.size() == 14 * 3 && patch.vertices.size() == 16);
      CHECK(patch.welded == (fins ? 2739U : 2735U));  // 나뉜 꼭짓점이 다시 하나가 됐다
      double area = 0.0;
      for (std::size_t t = 0; t < patch.triangles.size(); t += 3) {
        const auto &a = patch.vertices[patch.triangles[t]].position, &b = patch.vertices[patch.triangles[t + 1]].position, &c = patch.vertices[patch.triangles[t + 2]].position;
        const double up = (double{b[0]} - a[0]) * (double{c[1]} - a[1]) - (double{b[1]} - a[1]) * (double{c[0]} - a[0]);
        CHECK(up >= -1e-7);  // 둘레의 면과 같은 쪽
        area += up / 2;
      }
      CHECK(std::abs(area - 0.0016) < 1e-5);
      CHECK(patch.vertices[0].rgb == 0x808080 && patch.vertices[0].loaded && patch.vertices[0].filled);
    }
  const auto s = sheet(true, false, false);
  CHECK(fill_holes(s.vertices, s.triangles, 0.3).holes == 2);  // 20 cm 구멍을 담는 공은 28 cm
  CHECK(fill_holes(s.vertices, s.triangles, 0.01).triangles.empty());
  CHECK(fill_holes({{{NAN, 0, 0}, {}}, {{1, 0, 0}, {}}, {{0, 1, 0}, {}}}, {0, 1, 2}, 5.0).holes == 0);
}

TEST(hole_fill_makes_the_same_triangles_as_the_web_and_the_node) {  // 숫자는 tests/test_hole_fill.mjs 와 같다
  const auto digest = [](const HolePatch& patch) {
    std::uint32_t sum = 0;
    for (std::size_t t = 0; t < patch.triangles.size(); t += 3) {
      std::array<std::uint32_t, 3> at{};
      for (std::size_t k = 0; k < 3; ++k) {
        const auto& p = patch.vertices[patch.triangles[t + k]].position;
        at[k] = static_cast<std::uint32_t>(std::lround(p[0] * 100.0F) + 100 * std::lround(p[1] * 100.0F));
      }
      std::rotate(at.begin(), std::min_element(at.begin(), at.end()), at.end());
      sum += std::accumulate(at.begin(), at.end(), 2166136261U, [](std::uint32_t hash, std::uint32_t v) { return (hash ^ v) * 16777619U; });
    }
    return std::pair{patch.triangles.size() / 3, sum};
  };
  for (const bool split : {false, true}) {
    const auto s = sheet(split, true, true);
    CHECK((digest(fill_holes(s.vertices, s.triangles, 0.1)) == std::pair<std::size_t, std::uint32_t>{14, 959097545U}));
    CHECK((digest(fill_holes(s.vertices, s.triangles, 0.3)) == std::pair<std::size_t, std::uint32_t>{92, 1454565287U}));
  }
}

TEST(hole_fill_reads_a_mesh_in_the_order_of_its_blocks) {
  BlockMesh mesh;
  const auto one = [](float x) { return std::vector<MeshVertex>{{{x, 0, 0}, {}}, {{x, 1, 0}, {}}, {{x, 0, 1}, {}}}; };
  mesh.set_block({5, 0, 0}, 1.0, one(5), {0, 1, 2});
  mesh.set_block({-3, 0, 0}, 1.0, one(-3), {0, 1, 2});
  mesh.set_block({4, 9, 0}, 1.0, one(4), {2, 1, 0});
  const auto [vertices, triangles] = mesh.gather();
  CHECK(vertices.size() == 9 && vertices[0].position[0] == -3 && vertices[3].position[0] == 4 && vertices[6].position[0] == 5);
  CHECK((triangles == std::vector<std::uint32_t>{0, 1, 2, 5, 4, 3, 6, 7, 8}));
}
