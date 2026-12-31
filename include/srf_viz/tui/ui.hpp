#pragma once
// TUI 창 띄우기 입구 (Facade · core::UiPort 구현). 페이지 · 플러그인은 창 클래스를 몰라도 된다:
//   ui.confirm({.title = "지도 저장", .question = "저장할까요?"}, [&](bool yes) { ... });
//   ui.run("지도 저장 중", services.call_service<...>(...), lifetime_.guard(), [&](const Res& r) { ui.toast("저장됨"); });
#include <functional>
#include <type_traits>
#include <optional>
#include <string>
#include <vector>

#include "srf_viz/core/lifetime.hpp"
#include "srf_viz/core/presentation/ui_port.hpp"
#include "srf_viz/core/task.hpp"
#include "srf_viz/core/tone.hpp"
#include "srf_viz/core/ui_spec.hpp"
#include "srf_viz/tui/busy_handle.hpp"
#include "srf_viz/tui/window.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

class Ui final : public core::UiPort {
 public:
  explicit Ui(Window& window) : window_(window) {}

  void confirm(core::ConfirmSpec spec, std::function<void(bool)> done) override;
  void input(core::InputSpec spec, std::function<void(std::optional<std::string>)> done) override;
  void select(std::string title, std::vector<std::string> options, std::function<void(std::optional<std::size_t>)> done,
              std::size_t initial = 0) override;
  // 여러 개 고르기 (고른 번호들 · 취소면 nullopt)
  void choose_many(std::string title, std::vector<std::string> options, std::vector<bool> checked,
                   std::function<void(std::optional<std::vector<std::size_t>>)> done) override;
  void form(core::FormSpec spec, std::function<void(std::optional<core::FormValues>)> done) override;
  void pager(std::string title, std::string text) override;
  [[nodiscard]] BusyHandle busy(std::string label);
  void toast(std::string text, core::Tone tone = core::Tone::Info) override;

  // 기다리는 일을 처리 중 창과 묶는다: 끝나면 창을 닫고, 성공이면 on_ok, 실패면 오류 알림
  template <class T>
  void run(std::string label, const core::Task<T>& task, core::Lifetime::Guard guard,
           std::type_identity_t<std::function<void(const T&)>> on_ok) {  // T 는 task 로만 정한다 (람다를 바로 넘길 수 있게)
    auto handle = std::make_shared<BusyHandle>(busy(label));
    task.then(guard, [this, handle, label, on_ok = std::move(on_ok)](const core::Result<T>& result) {
      handle->close();
      if (!result) {
        toast(i18n::text("srf-viz.ui.failed", label.c_str(), result.error().c_str()), core::Tone::Error);
        return;
      }
      if (on_ok) on_ok(result.value());
    });
  }

  [[nodiscard]] Window& window() { return window_; }

 private:
  Window& window_;
};

}  // namespace srf_viz::tui
