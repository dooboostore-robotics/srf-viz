#pragma once

namespace srf_viz::qt {

class VizModel;

// 고른 대상과 기준 ★ 을 이름으로 기억한다 (QSettings targets · target_reference): 다시 켜면 그 이름의 로봇이 붙을 때 대상 · 기준이 된다
class TargetMemory {
 public:
  explicit TargetMemory(VizModel& model);
  void keep();  // 지금 고른 것을. 고른 것이 없으면 (붙은 App 이 없다) 그대로 둔다

 private:
  VizModel& model_;
};

}  // namespace srf_viz::qt
