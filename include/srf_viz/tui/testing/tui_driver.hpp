#pragma once
// 시험 운전수: 진짜 터미널 없이 App 에 키를 넣고 화면 글을 읽는다 (헤드리스 ftxui::Screen).
//   TuiDriver d(app); d.press("down").press("enter"); CHECK(d.shows("지도"));
// shows 는 마지막으로 그린 화면만 본다 (앞 화면에 남은 글로 통과하지 않게).
#include <string>
#include <string_view>

namespace srf_viz::tui {

class App;

class TuiDriver {
 public:
  explicit TuiDriver(App& app, int width = 120, int height = 40) : app_(app), width_(width), height_(height) {}

  TuiDriver& press(const std::string& key);
  TuiDriver& open_tab(const std::string& id);  // 오른쪽 탭 (메인 항목의 key)
  TuiDriver& type(std::string_view text);
  // tick 한 번 + 그리기 → 화면 글 (줄 끝 공백은 뗀다)
  const std::string& draw();
  [[nodiscard]] bool shows(std::string_view text);
  [[nodiscard]] const std::string& last() const { return screen_; }

 private:
  App& app_;
  int width_;
  int height_;
  std::string screen_;
};

}  // namespace srf_viz::tui
