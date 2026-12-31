#pragma once

namespace srf_viz::qt {

class VizModel;

// 고른 대상과 기준 ★ 을 이름으로 기억한다 (QSettings targets · target_reference): 다시 켜면 그 이름의 로봇이 붙을 때 대상 · 기준이 된다
class TargetMemory {
 public:
  explicit TargetMemory(VizModel& model);
  void keep();  // 지금 사람이 고른 것을. 저절로 뽑힌 App · 지난번 고름 가운데 붙은 것만으로는 덮지 않는다

 private:
  VizModel& model_;
};

}  // namespace srf_viz::qt
