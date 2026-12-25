#pragma once
// 3D 지도의 메시 (nvblox_msgs/Mesh 모양 — 바뀐 블록만 온다) 를 블록으로 들고 있다가 CPU 로 칠한다 (Qt 3D 는 OpenGL 없이 그린다). 웹 artifacts/web/src/draw/mesh3d.ts 와 같은 규칙.
//   블록은 2 m 쯤의 덩이로 묶어 덩이째 화면 밖을 거른다. 양면을 다 그리고 (채운 면은 앞만. 보는 쪽으로 법선을 뒤집어) 약한 방향 빛을 준다.
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "srf_engine/msgs/nvblox_msgs.hpp"
#include "srf_viz/core/point_boxes.hpp"

namespace srf_viz::core {

struct MeshVertex {
  std::array<float, 3> position;  // map (m)
  std::array<float, 3> normal;
  std::uint32_t rgb = 0;          // 0xRRGGBB
  bool loaded = false;            // 불러온 지도의 면
  bool filled = false;            // 채운 면 (본 적 없다) — 앞에서만 보인다: 뒤에서 보면 뚜껑 · 바깥 껍데기가 방 안을 가린다
};
// 노드가 색의 a 에 적은 종류: 지금 본 면 1.0 · 불러온 면 0.9 · 지금 채운 면 0.5 · 불러온 지도의 채운 면 0.4 아래
[[nodiscard]] bool loaded_face(float alpha);
[[nodiscard]] inline bool filled_face(float alpha) { return alpha < 0.7F; }

struct MeshLook {
  bool live = true, loaded = true;  // 지금 쌓은 면 · 불러온 면
  // 로봇 부품 (qt/robot_model.hpp): 꼭짓점 색 대신 한 색, 모양이 보이게 빛을 더 세게. light = 메시 좌표의 빛 방향 (길이 1)
  struct Paint {
    std::uint32_t rgb;  // 0xRRGGBB
    std::array<float, 3> light;
  };
  std::optional<Paint> paint{};
};

class BlockMesh {
 public:
  using Index = std::array<std::int32_t, 3>;

  void clear();
  // 온 메시지 하나를 넣는다 (clear 면 다 버리고 받는다). 법선이 없으면 삼각형에서 구한다. 메시지가 빠졌으면 (seq 가 건너뛰었다) false — 내는 노드의 get_mesh 를 불러 답을 apply_whole 에 준다.
  //   그 답을 기다리는 동안 온 것은 모아 두었다가 답보다 새 것만 넣는다 (clear 가 오면 그것이 전체이니 기다림이 끝난다)
  bool apply(const srf_engine::msgs::nvblox_msgs::Mesh& message);
  // 바뀐 블록만 오는 토픽을 구독한 바로 뒤: 비우고, 곧 부를 get_mesh 의 답을 기다린다
  void wait_whole();
  // get_mesh 의 답 (빈 BlockMesh 에 apply 한 것 — 큰 것을 잠그지 않고 만들게). 그 사이의 것도 빠졌으면 false: 다시 부른다
  bool apply_whole(BlockMesh whole);
  // 그 번호의 옛 블록을 통째로 바꾼다. 꼭짓점이 없으면 지운다
  void set_block(const Index& index, double block_size, std::vector<MeshVertex> vertices, std::vector<std::uint32_t> triangles);
  [[nodiscard]] std::size_t triangles() const { return triangles_; }
  [[nodiscard]] bool empty() const { return triangles_ == 0; }
  // {낮은 모서리, 높은 모서리}. 비었으면 nullopt
  [[nodiscard]] std::optional<std::pair<std::array<float, 3>, std::array<float, 3>>> bounds() const;

  // 모든 블록을 한 벌로, 블록 번호 차례로 (꼭짓점은 블록마다 따로라 겹친다): hole_fill.hpp 가 쓴다
  [[nodiscard]] std::pair<std::vector<MeshVertex>, std::vector<std::uint32_t>> gather() const;

  void draw(const ScreenMatrix& screen, PointCanvas& canvas, const MeshLook& look = {}) const;

 private:
  struct Block {
    std::vector<MeshVertex> vertices;
    std::vector<std::uint32_t> triangles;
  };
  struct Chunk {
    std::map<Index, Block> blocks;
    std::array<float, 3> low, high;
  };
  std::map<Index, Chunk> chunks_;
  std::size_t triangles_ = 0;
  std::uint32_t seq_ = 0;  // 마지막 메시지 (0 = 없다)
  bool waiting_ = false;   // get_mesh 의 답을 기다린다
  std::vector<srf_engine::msgs::nvblox_msgs::Mesh> waited_;  // 그동안 온 것
};

}  // namespace srf_viz::core
