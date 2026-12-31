#pragma once

#include <functional>

#include "scene/scene_frames.hpp"
#include "scene/scene_tool.hpp"

namespace srf_viz::qt::scene {

class SceneCamera;

// 바닥 한 점 찍기: 다음 왼쪽 클릭이 닿은 바닥의 map 좌표를 한 번 넘긴다
class PickPoint final : public SceneTool {
  Q_OBJECT

 public:
  using Pick = std::function<void(std::optional<QPointF> map_point)>;
  PickPoint(const VizModel& model, const SceneCamera& camera) : frames_(model), camera_(camera) {}
  void ask(Pick pick);  // the one that asked before gets nullopt. nullptr = nobody asks any more
  [[nodiscard]] bool asked() const { return static_cast<bool>(pick_); }

  bool press(const ScenePointer& pointer) override;
  bool move(const ScenePointer&) override { return false; }
  bool release(const ScenePointer&) override { return false; }

 private:
  const SceneFrames frames_;
  const SceneCamera& camera_;
  Pick pick_;
};

}  // namespace srf_viz::qt::scene
