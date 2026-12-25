#pragma once
// 휴대폰의 지금 자세: 상자 하나와 그 x · y · z 축, 바닥의 원. 화면 쪽이 front, 화면을 볼 때의 오른쪽이 right, 위쪽이 top 이다. 웹의 artifacts/web/src/plugin-parts/attitude.ts 와 같은 그림.
#include <QWidget>

#include <array>
#include <optional>

#include "srf_engine/msgs.hpp"

namespace srf_viz::qt {

class AttitudeView final : public QWidget {
 public:
  // box = 가로 (x) · 세로 (y) · 두께 (z) 비율. 앞면 (+z) 이 밝다 — 휴대폰의 화면
  explicit AttitudeView(std::array<double, 3> box, QWidget* parent = nullptr);
  void set(std::optional<srf_engine::msgs::Quaternion> orientation);  // 없음 = 방향 값이 없다

 protected:
  void paintEvent(QPaintEvent* event) override;

 private:
  std::array<double, 3> box_;
  std::optional<srf_engine::msgs::Quaternion> orientation_;
};

}  // namespace srf_viz::qt
