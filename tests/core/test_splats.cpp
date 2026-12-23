// 스플랫: 장들을 한 벌로 · 앞의 것이 뒤를 가린다 · 반투명 · 줄여 그리기 · 다른 모양은 거절
#include "srf_viz/core/splats.hpp"

#include <cmath>
#include <cstring>

#include "support/check.hpp"

using namespace srf_viz::core;

namespace {
const char* const kNames[] = {"x", "y", "z", "f_dc_0", "f_dc_1", "f_dc_2", "opacity", "scale_0", "scale_1", "scale_2", "rot_0", "rot_1", "rot_2", "rot_3"};
using Row = std::array<float, 14>;

Row splat(float z, int channel, float opacity = 9.0F) {  // 원점 위 z, 한 색, 시그마 0.2 m
  Row row{0, 0, z, -1.772454F, -1.772454F, -1.772454F, opacity, std::log(0.2F), std::log(0.2F), std::log(0.2F), 1, 0, 0, 0};
  row[static_cast<std::size_t>(3 + channel)] = 1.772454F;
  return row;
}
srf_engine::msgs::PointCloud2 cloud(const std::vector<Row>& rows) {
  srf_engine::msgs::PointCloud2 out;
  for (std::uint32_t k = 0; k < 14; ++k) out.fields.push_back({kNames[k], k * 4, 7, 1});
  out.point_step = 56, out.width = static_cast<std::uint32_t>(rows.size());
  out.data.resize(rows.size() * 56);
  if (!rows.empty()) std::memcpy(out.data.data(), rows.data(), out.data.size());
  return out;
}
constexpr int kSize = 41;
// 위에서 (z = 5) 내려다보는 카메라: 1 m = 100 px / 거리
const ScreenMatrix kScreen{{{100, 0, -20.5, 102.5}, {0, -100, -20.5, 102.5}, {0, 0, -1, 5}}};
std::uint32_t center(const Splats& splats, int step = 1) {
  PointCanvas canvas(kSize, kSize);
  splats.draw(kScreen, canvas, step);
  CHECK(canvas.pixels[0].load() == 0);  // 구석에는 아무것도 없다
  return static_cast<std::uint32_t>(canvas.pixels[kSize / 2 * kSize + kSize / 2].load());
}
}  // namespace

TEST(splats_nearest_covers_and_faint_is_blended) {
  const auto both = decode_splats(cloud({splat(0, 0), splat(1, 2)}));
  CHECK(both && both->count() == 2);
  for (const int step : {1, 2}) {
    const std::uint32_t top = center(*both, step);
    CHECK(top >> 24 > 250 && (top & 255) > 245 && (top >> 16 & 255) < 10);  // 위의 파랑
  }
  const std::uint32_t mixed = center(*decode_splats(cloud({splat(0, 0), splat(1, 2, 0.0F)})));  // 위의 것이 반투명
  CHECK(std::abs(static_cast<int>(mixed & 255) - 128) < 4 && std::abs(static_cast<int>(mixed >> 16 & 255) - 127) < 4);
  CHECK(std::abs(static_cast<int>(center(*decode_splats(cloud({splat(0, 1, 0.0F)}))) >> 24) - 128) < 3);  // 뒤가 비면 덮은 만큼의 알파
  CHECK(center(*decode_splats(cloud({splat(6, 0)}))) == 0);  // 카메라 뒤
}

TEST(splats_of_another_shape_are_refused) {
  CHECK(decode_splats(cloud({}))->count() == 0);
  auto wrong = cloud({splat(0, 0)});
  wrong.fields[6].name = "alpha";
  CHECK(!decode_splats(wrong));
  auto cut = cloud({splat(0, 0)});
  cut.data.resize(20);
  CHECK(!decode_splats(cut));
}
