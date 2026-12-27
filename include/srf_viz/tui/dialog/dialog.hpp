#pragma once
// 모달 창 그리기의 부모 (Template Method · View): 틀 · 제목 · 크기 · 가운데 놓기 · 바닥 안내는 여기서, 박스 안 내용은 하위가 content(width) 로.
// 상태와 키 규칙은 core::DialogModel (하위가 가진 모델) — 이 부모는 키를 모델에 넘기기만 한다.
// 창이 떠 있는 동안 모든 키는 창이 먼저 받는다 (전역 키가 먹지 않는다).
#include <string>
#include <vector>

#include "srf_viz/core/presentation/dialogs/dialog_model.hpp"
#include "srf_viz/tui/component.hpp"

namespace srf_viz::tui {

class Dialog : public Component {
 public:
  using Outcome = core::DialogModel::Outcome;

  [[nodiscard]] bool focusable() const final { return true; }
  [[nodiscard]] const std::string& title() const { return model_.title(); }
  // Window 가 부른다
  Outcome handle(const core::Key& key) { return model_.on_key(key); }
  void on_tick() { model_.on_tick(); }
  [[nodiscard]] bool takes_text() const { return model_.takes_text(); }
  [[nodiscard]] ftxui::Element render(const RenderContext& context) final;

 protected:
  // model: 하위가 가진 모델 (하위 멤버 — 이 부모는 생성 중에 쓰지 않고 참조만 잡는다)
  explicit Dialog(core::DialogModel& model) : model_(model) {}
  [[nodiscard]] virtual std::vector<ftxui::Element> content(int width) = 0;
  // body 줄들 (공통 모양)
  [[nodiscard]] std::vector<ftxui::Element> body_elements() const;

 private:
  core::DialogModel& model_;
};

}  // namespace srf_viz::tui
