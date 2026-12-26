#pragma once
// tf_static 기억 (로봇마다 · 자식 좌표계마다 최신). tf_static 은 한 번만 오므로, 보는 로봇이 바뀌어 TF 버퍼를 비운 뒤 다시 넣는 데 쓴다. 어느 스레드든.
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "srf_engine/msgs.hpp"

namespace srf_viz::core {

class StaticTransforms {
 public:
  void remember(const std::string& app, const srf_engine::msgs::TransformStamped& transform);
  // 그 App 것 (app 이 비면 모든 App 것)
  [[nodiscard]] std::vector<srf_engine::msgs::TransformStamped> of(const std::string& app) const;

 private:
  mutable std::mutex mutex_;
  std::map<std::string, std::map<std::string, srf_engine::msgs::TransformStamped>> by_app_;  // 로봇 → 자식 → 변환
};

}  // namespace srf_viz::core
