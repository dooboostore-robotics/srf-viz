#pragma once
// 대상 고르기 창의 모델: 여러 개 고르기 (Space · a · Enter 확인 · Esc 취소) + 줄 끝의 E-STOP. 줄은 열린 동안에도 새로 고친다 (다시 켠 로봇의 새 id).
//   e 그 줄의 로봇을 바로 멈춘다 (E-STOP) · p 토크를 쥔 채 멈춘다 (E-PAUSE) · P 붙은 로봇 모두 E-PAUSE · r 푼다 (화면에 보인 누름만). 고르기와 상관없고 확인을 기다리지 않는다. 모두 멈추는 ! 는 전역 키
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "srf_viz/core/i18n.hpp"
#include "srf_viz/core/models/e_stop/e_stop_model.hpp"
#include "srf_viz/core/presentation/dialogs/dialog_model.hpp"
#include "srf_viz/core/robots.hpp"

namespace srf_viz::core {

class TargetsDialogModel final : public DialogModel {
 public:
  struct Line {
    std::string name, text;  // text: "[x] ★ ● pak#1a2b3c"
    bool current = false;
    EStopModel::Cell e_stop;
  };

  // on_reset: 풀라고 보냈다 (풀렸다는 알림은 부르는 쪽이)
  TargetsDialogModel(Robots& robots, EStopModel& e_stop, std::function<void(std::uint64_t)> on_reset);

  [[nodiscard]] const std::vector<Line>& draw();  // 그릴 줄을 새로 만든다. e · r 은 마지막에 그린 것에 듣는다

  Outcome on_key(const Key& key) override;
  [[nodiscard]] std::string footer() const override { return tr("srf-viz.targets_dialog_model.keys"); }
  [[nodiscard]] int preferred_width() const override { return 96; }

 private:
  Robots& robots_;
  EStopModel& e_stop_;
  std::function<void(std::uint64_t)> on_reset_;
  std::map<std::string, bool> checked_;  // 확인하기 전까지는 여기에만
  std::string current_;                  // 이름: 줄이 늘고 줄어도 같은 로봇에 머문다
  std::vector<Line> lines_;
};

}  // namespace srf_viz::core
