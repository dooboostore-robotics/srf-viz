// 블록 메시: 바꾸기 · 지우기 · 잘못된 번호, CPU 로 칠하기 (앞뒤 · 양면 · 불러온 면)
#include "srf_viz/core/block_mesh.hpp"
#include "support/check.hpp"

using namespace srf_viz::core;

namespace {
constexpr int kSize = 40;
// 위에서 (z = 5) 내려다보는 카메라: 1 m = 100 px / 거리
const ScreenMatrix kScreen{{{100, 0, -20, 100}, {0, -100, -20, 100}, {0, 0, -1, 5}}};

// z 높이의 한 변 1 m 정사각형 (가운데 원점)
void square(BlockMesh& mesh, BlockMesh::Index index, float z, std::uint32_t rgb, float alpha = 1.0F, float up = 1.0F, bool turned = false) {
  std::vector<MeshVertex> vertices;
  for (const auto& [x, y] : {std::pair{-0.5F, -0.5F}, {0.5F, -0.5F}, {0.5F, 0.5F}, {-0.5F, 0.5F}}) vertices.push_back({{x, y, z}, {0, 0, up}, rgb, loaded_face(alpha), filled_face(alpha)});
  mesh.set_block(index, 0.24, vertices, turned ? std::vector<std::uint32_t>{0, 2, 1, 0, 3, 2} : std::vector<std::uint32_t>{0, 1, 2, 0, 2, 3});
}
std::uint32_t center(const BlockMesh& mesh, const MeshLook& look = {}) {
  PointCanvas canvas(kSize, kSize);
  mesh.draw(kScreen, canvas, look);
  return static_cast<std::uint32_t>(canvas.pixels[kSize / 2 * kSize + kSize / 2].load());
}
bool reddish(std::uint32_t argb) { return (argb >> 16 & 255) > 150 && (argb & 255) < 60; }
bool bluish(std::uint32_t argb) { return (argb & 255) > 150 && (argb >> 16 & 255) < 60; }
}  // namespace

TEST(block_mesh_replaces_and_removes_blocks) {
  BlockMesh mesh;
  square(mesh, {0, 0, 0}, 0, 0xff0000);
  square(mesh, {-1, 0, 0}, 1, 0x0000ff);
  CHECK(mesh.triangles() == 4);
  square(mesh, {0, 0, 0}, 0, 0xff0000);  // 같은 번호 = 바꾸기
  CHECK(mesh.triangles() == 4);
  mesh.set_block({-1, 0, 0}, 0.24, {}, {});
  CHECK(mesh.triangles() == 2);
  mesh.set_block({0, 0, 0}, 0.24, {MeshVertex{}}, {0, 1, 2});  // 꼭짓점을 벗어난 번호
  CHECK(mesh.empty() && !mesh.bounds());
}

TEST(block_mesh_paints_the_nearest_face_from_both_sides) {
  BlockMesh mesh;
  CHECK(center(mesh) == 0);
  square(mesh, {0, 0, 0}, 0, 0xff0000);
  CHECK(reddish(center(mesh)));
  square(mesh, {0, 0, 5}, 1, 0x0000ff, 1.0F, -1.0F);  // 위의 것이 가린다 · 법선이 뒤를 봐도 어둡지 않다
  CHECK(bluish(center(mesh)));
  CHECK((center(mesh) & 255) > 240);
}

TEST(block_mesh_takes_messages) {
  using srf_engine::msgs::nvblox_msgs::make_mesh;
  auto message = make_mesh({{-0.5F, -0.5F, 0}, {0.5F, -0.5F, 0}, {0.5F, 0.5F, 0}, {-0.5F, 0.5F, 0}}, {}, {{255, 0, 0}, {255, 0, 0}, {255, 0, 0}, {255, 0, 0}}, {{0, 1, 2}, {0, 2, 3}}, 0, 10.0F, "map", 0.0);
  message.seq = 7;
  BlockMesh mesh;
  CHECK(mesh.apply(message));  // clear 로 시작
  CHECK(mesh.triangles() == 2);
  CHECK((center(mesh) >> 16 & 255) > 245);  // 법선이 없어도 위를 보는 면으로 구해 밝다 (빛 0.98)
  message.clear = false, message.seq = 8;
  message.blocks[0] = {};
  CHECK(mesh.apply(message) && mesh.triangles() < 2);  // 빈 블록 = 지우기
  message.seq = 10;
  CHECK(!mesh.apply(message));  // 9 가 빠졌다
}

// 구독 → get_mesh → 더 새 것만: 부르는 사이에 온 것이 답에 들어 있어도 · 답보다 새 것이어도 맞다
TEST(block_mesh_joins_the_whole_with_what_came_meanwhile) {
  using srf_engine::msgs::nvblox_msgs::make_mesh;
  // 메시지 seq 는 블록 (seq, 0, 0) 을 더한다 → 블록의 수 = 받은 메시지의 수
  const auto change = [](std::uint32_t seq) {
    const float x = 10.0F * static_cast<float>(seq) + 1.0F;
    auto message = make_mesh({{x, 1, 0}, {x + 1, 1, 0}, {x + 1, 2, 0}}, {}, {}, {{0, 1, 2}}, 0, 10.0F, "map", 0.0);
    message.clear = false, message.seq = seq;
    return message;
  };
  const auto whole = [&](std::uint32_t seq) {
    BlockMesh all;
    auto first = change(1);
    first.clear = true;
    all.apply(first);
    for (std::uint32_t i = 2; i <= seq; ++i) all.apply(change(i));
    return all;
  };
  for (const std::uint32_t answered : {4u, 5u, 6u, 7u}) {  // 5 · 6 · 7 이 기다리는 동안 왔다
    BlockMesh mesh;
    mesh.wait_whole();
    for (const std::uint32_t seq : {5u, 6u, 7u}) CHECK(mesh.apply(change(seq)));
    CHECK(mesh.empty());  // 전체가 없는 조각은 그리지 않는다
    CHECK(mesh.apply_whole(whole(answered)) && mesh.triangles() == 7);
    CHECK(mesh.apply(change(7)) && mesh.triangles() == 7);  // 늦게 온 옛 것
    CHECK(mesh.apply(change(8)) && mesh.triangles() == 8);
    CHECK(!mesh.apply(change(10)) && mesh.triangles() == 8);  // 9 를 잃었다: 다시 받는다
    CHECK(mesh.apply(change(11)));                             // 이미 기다리는 중
    CHECK(mesh.apply_whole(whole(9)) && mesh.triangles() == 11);
  }
  BlockMesh mesh;
  mesh.wait_whole();
  CHECK(mesh.apply(change(5)));
  CHECK(!mesh.apply_whole(whole(3)));  // 4 도 5 도 답에 없다: 또 부른다
  CHECK(mesh.apply_whole(whole(4)) && mesh.triangles() == 5);
  mesh.wait_whole();
  auto restarted = change(1);  // 노드가 다시 켜졌다: 전체가 토픽으로 온다
  restarted.clear = true;
  CHECK(mesh.apply(restarted) && mesh.apply(change(2)));
  CHECK(mesh.apply_whole(whole(9)) && mesh.triangles() == 2);  // 앞의 노드의 답은 버린다
}

TEST(block_mesh_tells_loaded_faces_apart) {
  CHECK(!loaded_face(1.0F) && loaded_face(0.9F) && !loaded_face(0.5F) && loaded_face(0.4F));
  BlockMesh mesh;
  square(mesh, {0, 0, 0}, 0, 0xff0000);
  square(mesh, {0, 0, 5}, 1, 0x0000ff, 0.9F);  // 불러온 면이 위에
  CHECK(bluish(center(mesh)));
  CHECK(reddish(center(mesh, {.live = true, .loaded = false})));
  CHECK(center(mesh, {.live = false, .loaded = false}) == 0);
}

TEST(block_mesh_shows_filled_faces_from_the_front_only) {
  for (const float alpha : {0.5F, 0.4F}) {
    BlockMesh mesh;
    square(mesh, {0, 0, 0}, 0, 0xff0000);
    square(mesh, {0, 0, 5}, 1, 0x0000ff, alpha, -1.0F, true);  // 방 위의 뚜껑: 앞이 아래를 본다
    CHECK(reddish(center(mesh)));                              // 위에서는 바닥이 보인다
    square(mesh, {0, 0, 5}, 1, 0x0000ff, alpha);
    CHECK(bluish(center(mesh)));
  }
}
