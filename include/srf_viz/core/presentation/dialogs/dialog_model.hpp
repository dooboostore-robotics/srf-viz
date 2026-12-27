#pragma once
// 모달 창의 상태와 키 규칙 (Presentation Model): 제목 · body · 바닥 안내 · 폭 · 테두리 뜻 · 키 하나 → 창 유지 / 닫기.
// 화면 (TUI · Qt) 의 Dialog 는 이 모델을 그리기만 한다 — 키 규칙은 여기 한 곳 (docs/architecture.md §4).
//   on_key(k)  Continue (창 유지) / Close (창 닫기 — 결과 콜백은 하위가 부른 뒤)     on_tick()  0.1 s 마다 (처리 중 돌기 등)
#include <string>
#include <utility>
#include <vector>

#include "srf_viz/core/key.hpp"
#include "srf_viz/core/tone.hpp"

namespace srf_viz::core {

class DialogModel {
 public:
  enum class Outcome { Continue, Close };

  explicit DialogModel(std::string title, std::vector<std::string> body = {}) : title_(std::move(title)), body_(std::move(body)) {}
  virtual ~DialogModel() = default;
  DialogModel(const DialogModel&) = delete;
  DialogModel& operator=(const DialogModel&) = delete;

  [[nodiscard]] const std::string& title() const { return title_; }
  // 결정 전에 알아야 할 것 (경고 · 현재값) — 내용 위에 한 줄씩
  [[nodiscard]] const std::vector<std::string>& body() const { return body_; }

  virtual Outcome on_key(const Key& key) = 0;
  virtual void on_tick() {}
  [[nodiscard]] virtual bool takes_text() const { return false; }  // "!" 도 글자다. 아니면 창이 떠 있어도 ! 는 E-STOP
  [[nodiscard]] virtual std::string footer() const { return {}; }
  [[nodiscard]] virtual int preferred_width() const { return 56; }  // 글자 수
  [[nodiscard]] virtual Tone frame_tone() const { return Tone::Accent; }

 protected:
  // 취소 키 (Esc · ←) — 창마다 같다
  [[nodiscard]] static bool is_cancel(const Key& key) { return key == "esc" || key == "left"; }

 private:
  std::string title_;
  std::vector<std::string> body_;
};

}  // namespace srf_viz::core
