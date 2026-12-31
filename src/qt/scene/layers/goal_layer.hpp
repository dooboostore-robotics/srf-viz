#pragma once

#include "scene/scene_frames.hpp"
#include "scene/scene_layer.hpp"

namespace srf_viz::qt::scene {

class GoalTool;

// 주행 목표: 그 높이에 점, 바닥까지 기둥, 도착 방향 화살표. 아직 안 보낸 목표는 주황
class GoalLayer final : public SceneLayer {
 public:
  GoalLayer(const VizModel& model, const GoalTool& tool) : frames_(model), tool_(tool) {}
  void paint(const SceneBrush& brush, const Apps& apps) override;

 private:
  const SceneFrames frames_;
  const GoalTool& tool_;
};

}  // namespace srf_viz::qt::scene
