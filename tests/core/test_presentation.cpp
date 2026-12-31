// 화면 모름 공용층 (core/presentation) 단위 시험: 창 모델 키 규칙 · 메뉴 이동 · 화면 틀 키 나누기. TUI 시험은 이것을 그리는지만 본다.
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "srf_viz/core/presentation/dialogs/busy_dialog_model.hpp"
#include "srf_viz/core/presentation/dialogs/confirm_dialog_model.hpp"
#include "srf_viz/core/presentation/dialogs/form_dialog_model.hpp"
#include "srf_viz/core/presentation/dialogs/input_dialog_model.hpp"
#include "srf_viz/core/presentation/dialogs/line_editing.hpp"
#include "srf_viz/core/presentation/dialogs/multi_select_dialog_model.hpp"
#include "srf_viz/core/presentation/dialogs/pager_dialog_model.hpp"
#include "srf_viz/core/presentation/dialogs/select_dialog_model.hpp"
#include "srf_viz/core/presentation/menus/fold_state.hpp"
#include "srf_viz/core/presentation/menus/menu_cursor.hpp"
#include "srf_viz/core/presentation/menus/section_cursor.hpp"
#include "srf_viz/core/presentation/plugin_registry.hpp"
#include "srf_viz/core/presentation/window/key_help.hpp"
#include "srf_viz/core/presentation/window/pane_layout.hpp"
#include "srf_viz/core/presentation/window/window_model.hpp"
#include "support/check.hpp"

using namespace srf_viz::core;
using Outcome = DialogModel::Outcome;

namespace {
Outcome press(DialogModel& d, const std::string& key) { return d.on_key(Key(key)); }
}  // namespace

// ---- 창 모델 ----

TEST(presentation_confirm_keys) {
  std::optional<bool> got;
  ConfirmDialogModel d({.question = "할까요?", .default_yes = true, .danger = true}, [&](bool y) { got = y; });
  CHECK(d.frame_tone() == Tone::Error);
  CHECK(d.footer().rfind("[Y/n]", 0) == 0);
  CHECK(press(d, "x") == Outcome::Continue && !got);
  CHECK(press(d, "enter") == Outcome::Close && got && *got);
  ConfirmDialogModel no({}, [&](bool y) { got = y; });
  CHECK(press(no, "left") == Outcome::Close && got && !*got);
  CHECK(press(no, "Y") == Outcome::Close && *got);
}

TEST(presentation_line_editing_utf8) {
  std::string s = "로봇 가";
  erase_last_glyph(s);
  CHECK(s == "로봇 ");
  CHECK(edit_line(s, Key("space")) && s == "로봇  ");
  CHECK(edit_line(s, Key("ctrl+u")) && s.empty());
  CHECK(!edit_line(s, Key("up")) && s.empty());
}

TEST(presentation_input_validates_defaults_and_secret) {
  std::optional<std::string> got;
  bool called = false;
  InputDialogModel d({.title = "이름", .prompt = "이름", .initial = "기본", .validate = not_empty("이름")}, [&](auto v) {
    called = true;
    got = v;
  });
  CHECK(d.default_hint() == "(empty = 기본)");
  CHECK(press(d, "가") == Outcome::Continue && d.value() == "가" && d.default_hint().empty());
  press(d, "backspace");
  CHECK(d.value().empty());
  CHECK(press(d, "enter") == Outcome::Close && got == std::optional<std::string>("기본"));
  InputDialogModel strict({.validate = not_empty("값")}, [&](auto v) { got = v; });
  CHECK(press(strict, "enter") == Outcome::Continue && !strict.error().empty());
  press(strict, "a");
  CHECK(strict.error().empty());  // 고치면 사유가 사라진다
  InputDialogModel secret({.secret = true}, {});
  press(secret, "a");
  press(secret, "b");
  CHECK(secret.shown_value() == "**");
  called = false;
  InputDialogModel cancel({}, [&](auto v) { called = true; got = v; });
  CHECK(press(cancel, "esc") == Outcome::Close && called && !got);
}

TEST(presentation_select_wraps_digits_and_mouse) {
  std::optional<std::size_t> got;
  SelectDialogModel d("고르기", {"a", "b", "c"}, 9, [&](auto v) { got = v; });
  CHECK(d.index() == 2);  // 처음 값은 범위로 자른다
  press(d, "down");
  CHECK(d.index() == 0);  // 돌아 감
  press(d, "up");
  CHECK(d.index() == 2);
  press(d, "2");
  CHECK(d.index() == 1 && d.row_text(1) == "2) b");
  press(d, "9");
  CHECK(d.index() == 1);
  press(d, "end");
  CHECK(d.index() == 2);
  press(d, "home");
  CHECK(d.index() == 0);
  CHECK(press(d, "enter") == Outcome::Close && got == std::optional<std::size_t>(0));
  SelectDialogModel empty("빈", {}, 0, [&](auto v) { got = v; });
  CHECK(press(empty, "enter") == Outcome::Continue);
  CHECK(press(empty, "esc") == Outcome::Close && !got);
}

TEST(presentation_multi_select_toggle_all) {
  std::optional<std::vector<std::size_t>> got;
  MultiSelectDialogModel d("여럿", {"pak", "pa23", "pz"}, {true}, [&](auto v) { got = v; });
  CHECK(d.row_text(0) == "[x] pak" && d.row_text(1) == "[ ] pa23");
  press(d, "a");  // 다 켜기
  CHECK(d.row_text(2) == "[x] pz");
  press(d, "a");  // 다 끄기
  CHECK(d.row_text(0) == "[ ] pak");
  press(d, "end");
  press(d, "space");
  CHECK(press(d, "enter") == Outcome::Close && got && *got == std::vector<std::size_t>({2}));
}

TEST(presentation_pager_scrolls_and_clamps) {
  std::string text;
  for (int i = 0; i < 40; ++i) text += "줄" + std::to_string(i) + "\n";
  PagerDialogModel d("결과", text);
  CHECK(d.total() == 40 && d.scrollable() && d.position_text() == "1-18/40");
  press(d, "up");
  CHECK(d.scroll() == 0);
  press(d, "pgdn");
  CHECK(d.scroll() == 18);
  press(d, "end");
  CHECK(d.scroll() == 22 && d.last() == 40);
  press(d, "home");
  CHECK(d.scroll() == 0);
  CHECK(press(d, "q") == Outcome::Close);
  PagerDialogModel empty("빈", "");
  CHECK(empty.lines() == std::vector<std::string>({"(no output)"}) && !empty.scrollable());
}

TEST(presentation_busy_ignores_keys) {
  BusyDialogModel d("지도 저장");
  CHECK(press(d, "esc") == Outcome::Continue);
  d.set_progress("1/2");
  CHECK(d.progress() == "1/2" && d.title() == "Working");
}

TEST(presentation_form_moves_cycles_and_validates) {
  std::optional<FormValues> got;
  FormDialogModel d({.title = "목표",
                     .fields = {{.key = "x", .label = "x [m]", .kind = FormField::Kind::Number, .value = "1", .hint = "미터"},
                                {.key = "mode", .label = "방식", .kind = FormField::Kind::Choice, .choices = {"한 점씩", "한 번에"}},
                                {.key = "loop", .label = "반복", .kind = FormField::Kind::Toggle}}},
                    [&](auto v) { got = v; });
  CHECK(d.display_value(0) == "1▏" && d.display_value(1) == "◀ 한 점씩 ▶" && d.display_value(2) == "[ ]");
  CHECK(d.hint() == "미터");
  press(d, "ctrl+u");
  press(d, "a");
  CHECK(press(d, "enter") == Outcome::Continue && d.error() == "x [m]: Not a number");
  press(d, "backspace");
  press(d, "2");
  press(d, "shift+tab");  // 앞으로 돌아 감 → 마지막 칸
  CHECK(d.field_index() == 2);
  press(d, "space");
  press(d, "up");
  press(d, "left");  // 돌아 감: 한 점씩 → 한 번에
  CHECK(d.display_value(1) == "◀ 한 번에 ▶");
  d.focus_field(0);
  CHECK(press(d, "enter") == Outcome::Close && got && got->at("x") == "2" && got->at("mode") == "한 번에" && got->at("loop") == "1");
}

// ---- 메뉴 이동 ----

TEST(presentation_menu_cursor_keys_and_digits) {
  auto now = MenuCursor::Clock::time_point{} + std::chrono::hours(1);
  MenuCursor cursor([&] { return now; });
  const std::vector<std::string> keys = {"1", "2", "s", "10", "b"};
  CHECK(cursor.on_key(Key("down"), keys) && cursor.index(keys.size()) == 1);
  CHECK(cursor.on_key(Key("end"), keys) && cursor.index(keys.size()) == 4);
  CHECK(cursor.on_key(Key("down"), keys) && cursor.index(keys.size()) == 0);  // 돌아 감
  CHECK(cursor.on_key(Key("s"), keys) && cursor.index(keys.size()) == 2);
  CHECK(!cursor.on_key(Key("b"), keys));  // 이동 키 글자는 항목 키로 안 쓴다 (Window 몫)
  CHECK(cursor.on_key(Key("1"), keys) && cursor.index(keys.size()) == 0);
  now += std::chrono::milliseconds(300);
  CHECK(cursor.on_key(Key("0"), keys) && cursor.index(keys.size()) == 3);  // 1 초 안에 1 0 → "10"
  CHECK(cursor.on_key(Key("1"), keys) && cursor.index(keys.size()) == 0);
  now += std::chrono::seconds(2);
  CHECK(!cursor.on_key(Key("0"), keys));  // 너무 늦게 친 0 은 새로 시작 → 없는 키
  CHECK(!cursor.on_key(Key("x"), keys));
  CHECK(!cursor.on_key(Key("down"), {}));
  cursor.move_to(9);
  CHECK(cursor.index(keys.size()) == 4 && cursor.index(0) == 0);  // 줄었으면 마지막 줄
}

TEST(presentation_plugin_registry_order_and_defaults) {
  struct P {
    int id;
  };
  PluginRegistry<P> registry;
  registry.add("b", [] { return std::make_unique<P>(P{2}); });
  registry.add("a", [] { return std::make_unique<P>(P{1}); }, false);
  registry.add("b", [] { return std::make_unique<P>(P{3}); });  // 다시 더하면 바꾸기 (순서 그대로)
  CHECK(registry.ids() == std::vector<std::string>({"b", "a"}));
  CHECK(registry.default_ids() == std::vector<std::string>({"b"}));
  CHECK(registry.has("a") && !registry.has("c") && registry.create("c") == nullptr);
  CHECK(registry.create("b")->id == 3);
}

// ---- 화면 틀 키 나누기 (가짜 Page · Dialog · Component) ----

namespace {

struct FakeComponent {
  bool can_focus = false;
  std::vector<std::string> eats;  // 받는 키
  std::vector<std::string> got;
  std::string hint;
  virtual ~FakeComponent() = default;
  [[nodiscard]] bool focusable() const { return can_focus; }
  [[nodiscard]] std::string hints() const { return hint; }
  bool on_key(const Key& key) {
    got.push_back(key.name());
    for (const auto& k : eats) {
      if (key == k) return true;
    }
    return false;
  }
};

struct FakeItem {
  std::string k;
  bool ok = true;
  int runs = 0;
  std::function<void()> action;
  [[nodiscard]] const std::string& key() const { return k; }
  [[nodiscard]] bool enabled() const { return ok; }
  [[nodiscard]] std::string label() const { return "항목"; }
  bool page = true;
  [[nodiscard]] bool opens_page() const { return page; }
  void activate() {
    ++runs;
    if (action) action();
  }
};

struct FakeMenu : FakeComponent {
  FakeItem item;
  bool has_item = true;
  FakeMenu() { hint = "메뉴 안내"; }
  [[nodiscard]] FakeItem* focused() { return has_item ? &item : nullptr; }
};

struct FakePage {
  std::string name;
  FakeMenu menu_;
  FakeComponent view_;
  bool map = false;
  bool has_view = false;
  std::vector<FakeItem*> items;  // 메인 메뉴 항목 (탭)
  int entered = 0, left = 0, ticks = 0;
  explicit FakePage(std::string n, bool focus_main = false, bool big_view = false) : name(std::move(n)), map(focus_main), has_view(big_view) {
    view_.can_focus = true;
  }
  [[nodiscard]] std::string title() const { return name; }
  FakeMenu& menu() { return menu_; }
  FakeComponent* main_view() { return has_view ? &view_ : nullptr; }
  [[nodiscard]] std::vector<FakeItem*> visible_items() const { return items; }
  [[nodiscard]] bool focus_main_on_enter() const { return map; }
  void on_enter() { ++entered; }
  void on_leave() { ++left; }
  void tick() { ++ticks; }
};

struct FakeDialog {
  [[nodiscard]] bool takes_text() const { return false; }
  std::string title;
  int ticks = 0;
  std::vector<std::string> got;
  DialogModel::Outcome handle(const Key& key) {
    got.push_back(key.name());
    return key == "esc" || key == "enter" ? DialogModel::Outcome::Close : DialogModel::Outcome::Continue;
  }
  void on_tick() { ++ticks; }
};

using Model = WindowModel<FakePage, FakeDialog, FakeComponent>;

struct WindowFixture {
  Navigator<FakePage> navigator;
  FakePage main{"메인"};
  FakeComponent left;
  FakeComponent map;
  FakeComponent states;
  std::vector<std::string> toasts;
  std::string help;
  int follow = 0;
  std::vector<std::string> select_options;
  std::function<void(std::optional<std::size_t>)> select_done;
  Model model{navigator, main, left, map, states,
              {.pager = [this](std::string title, std::string text) {
                 help = text;
                 return std::make_unique<FakeDialog>(FakeDialog{std::move(title)});
               },
               .toast = [this](std::string text, Tone) { toasts.push_back(text); },
               .help_extra = "마우스 줄",
               .global_key = [this](const Key& k) { return k == "r" && ++follow > 0; },
               .select = [this](std::string title, std::vector<std::string> options, std::function<void(std::optional<std::size_t>)> done) {
                 select_options = std::move(options);
                 select_done = std::move(done);
                 return std::make_unique<FakeDialog>(FakeDialog{std::move(title)});
               }}};
  WindowFixture() { map.can_focus = true; }
  void key(const std::string& k) { model.on_key(Key(k)); }
  void tab(const std::string& id) {
    model.open_tab(id);
    model.tick();
  }
  void home() {
    model.home();
    model.tick();
  }
};

}  // namespace

TEST(presentation_window_stack_is_deferred_and_paths) {
  WindowFixture f;
  CHECK(f.main.entered == 1);  // 처음 메인에 들어간다
  CHECK(f.model.focus() == WindowFocus::Right);  // 처음 포커스 = 오른쪽 메뉴
  auto page = std::make_unique<FakePage>("카운터");
  FakePage* counter = page.get();
  f.model.push(std::move(page));
  CHECK(f.model.depth() == 0);  // 키 처리 / tick 뒤에 바뀐다
  f.model.tick();
  CHECK(f.model.depth() == 1 && f.main.left == 1 && counter->entered == 1 && f.model.path() == "메인 › 카운터");
  f.key("b");  // 뒤로
  CHECK(f.model.depth() == 0 && f.main.entered == 2);
  CHECK(!f.model.navigate("없는길") && f.toasts.back() == "No such screen: 없는길");
  f.navigator.route("map", [](const Params&) { return std::make_unique<FakePage>("지도", true); });
  CHECK(f.model.navigate("map"));
  f.model.tick();
  CHECK(f.model.focus() == WindowFocus::Main && f.model.view() == nullptr);  // 지도에서 일하는 화면은 가운데 (지도) 부터
  f.model.push(std::make_unique<FakePage>("셋"));
  f.model.tick();
  f.home();
  CHECK(f.model.depth() == 0 && f.model.focus() == WindowFocus::Right);
  f.key("esc");  // 메인에서 Esc 는 아무것도
  CHECK(f.model.depth() == 0);
}

TEST(presentation_window_dialog_first_then_ring_then_focused) {
  WindowFixture f;
  const auto id = f.model.open(std::make_unique<FakeDialog>());
  FakeDialog* d = f.model.find(id);
  f.key("q");
  f.key("tab");
  CHECK(!f.model.quit_requested() && d->got == std::vector<std::string>({"q", "tab"}));  // 창이 모든 키를 먹는다
  CHECK(!f.model.focused(WindowFocus::Right));
  f.model.tick();
  CHECK(d->ticks == 1);
  f.key("esc");
  CHECK(f.model.modal() == nullptr && f.model.focused(WindowFocus::Right));
  // Tab 고리: 왼쪽 → 가운데 → 오른쪽 → 상태바, 포커스할 수 있는 곳만
  f.key("tab");
  CHECK(f.model.focus() == WindowFocus::Main);  // 왼쪽은 비어 있어 건너뛰고 돌아 감
  f.left.can_focus = true;
  f.states.can_focus = true;
  f.key("shift+tab");
  CHECK(f.model.focus() == WindowFocus::Left);
  f.key("shift+tab");
  CHECK(f.model.focus() == WindowFocus::States);
  f.key("tab");
  f.key("tab");
  f.key("tab");
  CHECK(f.model.focus() == WindowFocus::Right);
  // 포커스된 부품이 먼저, 못 받은 Esc 는 오른쪽으로
  f.key("tab");
  f.states.eats = {"left"};
  f.key("left");
  CHECK(f.model.focus() == WindowFocus::States && f.states.got.back() == "left");
  f.key("esc");
  CHECK(f.model.focus() == WindowFocus::Right);
  // 상태 칸이 사라지면 오른쪽으로
  f.key("tab");
  f.states.can_focus = false;
  f.key("x");
  CHECK(f.model.focus() == WindowFocus::Right);
  // 왼쪽에서 못 받은 키도 전역 (r = 화면이 준 전역 키)
  f.model.set_focus(WindowFocus::Left);
  f.key("r");
  CHECK(f.follow == 1 && f.left.got.back() == "r");
}

TEST(presentation_window_tabs_of_the_right_side_by_arrows) {
  WindowFixture f;
  FakeItem map{"g"}, log{"l"}, teleop{"t"};
  map.action = [&] { f.model.push(std::make_unique<FakePage>("지도", true)); };  // 가운데로 포커스를 가져가는 화면
  log.action = [&] { f.model.push(std::make_unique<FakePage>("로그")); };
  teleop.page = false;  // 창만 여는 탭
  f.main.items = {&map, &log, &teleop};
  f.key("tab");
  CHECK(f.model.focus() == WindowFocus::Tabs && f.model.chosen_tab().empty());
  f.key("right");  // 옮기는 대로 열리고 포커스는 탭 줄에 남는다
  CHECK(f.model.active_tab() == "g" && f.model.focus() == WindowFocus::Tabs);
  f.key("right");
  CHECK(f.model.active_tab() == "l" && f.model.depth() == 1 && f.model.focus() == WindowFocus::Tabs);
  f.key("right");  // 창만 여는 탭은 고르기만 — Enter 가 연다
  CHECK(f.model.chosen_tab() == "t" && f.model.active_tab() == "l" && teleop.runs == 0);
  f.key("enter");
  CHECK(teleop.runs == 1);
  f.key("right");  // 한 바퀴: 개요
  CHECK(f.model.chosen_tab().empty() && f.model.depth() == 0 && f.model.focus() == WindowFocus::Tabs);
  f.key("left");
  f.key("left");
  CHECK(f.model.active_tab() == "l");
  f.key("enter");  // 안으로
  CHECK(f.model.focus() == WindowFocus::Right && f.model.active_tab() == "l");
}

TEST(presentation_window_menu_enter_disabled_help_quit_and_hints) {
  WindowFixture f;
  f.key("enter");
  CHECK(f.main.menu_.item.runs == 1);
  f.main.menu_.item.ok = false;
  f.key("enter");
  CHECK(f.main.menu_.item.runs == 1 && f.toasts.back() == "Not available now: 항목");
  f.main.menu_.eats = {"down"};
  f.key("down");
  CHECK(f.main.menu_.got.back() == "down");
  CHECK(f.model.hints() == "메뉴 안내 · Space fold · Tab next side · [ ] fold a side");
  f.key("?");
  CHECK(f.model.modal() != nullptr && f.help.find("Keys (the same") == 0);
  CHECK(f.help.find("  마우스 줄\n") != std::string::npos && f.help.find("Here: 메뉴 안내") != std::string::npos);
  f.key("esc");
  f.model.set_focus(WindowFocus::Main);
  f.map.hint = "지도 안내";
  CHECK(f.model.hints() == "지도 안내 · Tab next side · [ ] fold a side");
  f.key("q");
  CHECK(f.model.quit_requested());
}

TEST(presentation_window_tabs_open_by_name_and_have_no_letters) {
  WindowFixture f;
  FakeItem nav{.k = "n"};
  FakeItem teleop{.k = "d"};
  nav.action = [&] { f.model.push(std::make_unique<FakePage>("주행", true)); };
  teleop.action = [&] { f.model.open(std::make_unique<FakeDialog>()); };
  f.main.items = {&nav, &teleop};
  f.key("n");  // 탭에는 단축키가 없다
  CHECK(f.model.depth() == 0 && nav.runs == 0);
  f.tab("n");
  CHECK(f.model.depth() == 1 && f.model.active_tab() == "n" && f.model.path() == "메인 › 주행");
  f.model.push(std::make_unique<FakePage>("둘"));
  f.model.tick();
  f.model.set_focus(WindowFocus::Main);
  f.tab("n");  // 쌓인 화면을 걷고 그 탭을 새로
  CHECK(f.model.depth() == 1 && nav.runs == 2 && f.model.path() == "메인 › 주행");
  f.tab("d");  // 창만 여는 항목은 오른쪽을 그대로
  CHECK(f.model.depth() == 1 && f.model.modal() != nullptr && f.model.active_tab() == "n");
  f.key("esc");
  f.home();
  CHECK(f.model.depth() == 0 && f.model.active_tab().empty());
  nav.ok = false;
  f.tab("n");
  CHECK(f.model.depth() == 0 && f.toasts.back() == "Not available now: 항목");
}

TEST(presentation_window_page_item_keys_run_from_any_focus) {
  WindowFixture f;
  FakeItem map_tab{.k = "g"};
  FakeItem nav_tab{.k = "n"};
  map_tab.action = [&] { f.model.push(std::make_unique<FakePage>("지도")); };
  FakePage* nav = nullptr;
  FakeItem goal{.k = "g"};
  nav_tab.action = [&] {
    auto page = std::make_unique<FakePage>("주행", true);  // 지도에서 일하는 화면 — 열면 가운데에 포커스
    page->items = {&goal};
    nav = page.get();
    f.model.push(std::move(page));
  };
  f.main.items = {&map_tab, &nav_tab};
  f.tab("n");
  CHECK(f.model.focus() == WindowFocus::Main && nav != nullptr);
  f.key("g");  // 열자마자 g = 이 화면의 "목표 찍고 가기" (이름이 g 인 탭이 아님)
  CHECK(goal.runs == 1 && map_tab.runs == 0 && f.model.path() == "메인 › 주행");
  CHECK(!nav->menu_.got.empty() && nav->menu_.got.back() == "g");  // 메뉴 커서도 그 항목으로
  f.model.set_focus(WindowFocus::Right);
  f.key("g");  // 오른쪽에서도 같다 — 글자 = 바로 실행 (Enter 없이)
  CHECK(goal.runs == 2 && map_tab.runs == 0);
  f.key("n");  // 이 화면이 갖지 않은 글자는 아무것도
  CHECK(nav_tab.runs == 1);
  goal.ok = false;
  f.key("g");
  CHECK(goal.runs == 2 && f.toasts.back() == "Not available now: 항목");
  f.model.toggle_right();  // 오른쪽 칸을 닫으면 화면 글자가 아니다
  f.key("g");
  CHECK(goal.runs == 2 && map_tab.runs == 0);
}

TEST(presentation_window_main_views_follow_stack) {
  WindowFixture f;
  CHECK(f.model.views().size() == 1 && &f.model.main_component() == &f.map);  // 지도뿐
  auto log = std::make_unique<FakePage>("로그", false, true);
  FakePage* log_page = log.get();
  f.model.push(std::move(log));
  f.model.tick();
  CHECK(f.model.view() == log_page && &f.model.main_component() == &log_page->view_);  // 큰 보기를 가진 화면이 열리면 그것
  CHECK(f.model.views() == std::vector<FakePage*>({nullptr, log_page}));
  f.model.set_focus(WindowFocus::Main);
  f.key("<");
  CHECK(f.model.view() == nullptr);  // 지도로
  f.key(">");
  CHECK(f.model.view() == log_page);
  f.model.push(std::make_unique<FakePage>("주행", true));  // 지도에서 일하는 화면 → 지도
  f.model.tick();
  CHECK(f.model.view() == nullptr && f.model.views().size() == 2);
  f.key("esc");  // 가운데 → 오른쪽
  f.key("esc");  // 뒤로 — 로그 보기는 아직 쌓여 있다
  CHECK(f.model.depth() == 1 && f.model.view() == nullptr);
  f.model.show_view(log_page);
  f.key("b");  // 로그가 닫히면 지도로
  CHECK(f.model.depth() == 0 && f.model.view() == nullptr && &f.model.main_component() == &f.map);
  f.model.focus_map();
  CHECK(f.model.focus() == WindowFocus::Main);
}

TEST(presentation_window_close_and_reopen_views) {
  WindowFixture f;
  f.key("ctrl+w");  // 마지막 보기는 닫을 수 없다 (지도도 다른 보기가 있으면 닫힌다)
  CHECK(f.model.views().size() == 1 && f.toasts.back().starts_with("The last view stays open"));
  f.key("ctrl+t");  // 닫은 보기가 없으면 창 없이 알림
  CHECK(f.model.modal() == nullptr && f.toasts.back().starts_with("No closed views"));
  auto log = std::make_unique<FakePage>("로그", false, true);
  FakePage* log_page = log.get();
  f.model.push(std::move(log));
  auto tail = std::make_unique<FakePage>("꼬리", false, true);
  FakePage* tail_page = tail.get();
  f.model.push(std::move(tail));
  f.model.tick();
  CHECK(f.model.view() == tail_page);
  f.key("ctrl+w");  // 보이던 보기를 닫으면 남은 맨 위 보기로
  CHECK(f.model.view() == log_page && f.model.views() == std::vector<FakePage*>({nullptr, log_page}));
  CHECK(f.model.closed_views() == std::vector<FakePage*>({tail_page}));
  f.key("ctrl+w");
  CHECK(f.model.view() == nullptr && f.model.views().size() == 1 && f.model.closed_views().size() == 2);
  f.model.show_view(log_page);  // 닫은 보기로는 못 간다
  CHECK(f.model.view() == nullptr);
  f.key("ctrl+t");  // 닫은 보기를 고르는 창 (쌓인 차례)
  CHECK(f.model.modal() != nullptr && f.select_options == std::vector<std::string>({"로그", "꼬리"}));
  f.select_done(1);
  f.key("esc");  // 창 닫기
  CHECK(f.model.modal() == nullptr && f.model.view() == tail_page && f.model.closed_views() == std::vector<FakePage*>({log_page}));
  f.key("ctrl+t");
  f.select_done(std::nullopt);  // 취소 = 그대로
  f.key("esc");
  CHECK(f.model.closed_views().size() == 1);
  f.model.set_focus(WindowFocus::Right);
  f.key("b");  // 꼬리 화면이 걷히면 그 보기도 사라진다
  f.key("b");  // 로그 화면 (닫힌 채) 이 걷히면 닫은 목록에서도 빠진다
  CHECK(f.model.depth() == 0 && f.model.closed_views().empty() && f.model.views().size() == 1);
}

TEST(presentation_window_collapse_columns_and_fold_right) {
  WindowFixture f;
  f.left.can_focus = true;
  f.model.set_focus(WindowFocus::Left);
  f.key("[");  // 왼쪽 칸 접기 → 포커스는 오른쪽으로
  CHECK(!f.model.left_open() && f.model.focus() == WindowFocus::Right);
  f.key("tab");
  f.key("tab");
  CHECK(f.model.focus() == WindowFocus::Right);  // 접힌 칸은 고리에서 빠진다
  f.key("]");
  CHECK(!f.model.right_open() && f.model.focus() == WindowFocus::Main);
  f.key("]");
  f.key("[");
  CHECK(f.model.right_open() && f.model.left_open());
  // 오른쪽 패널 접기: Space · 접힌 동안 Enter/Space 펴기 · 탭마다 기억
  f.model.set_focus(WindowFocus::Right);
  f.key("space");
  CHECK(f.model.right_folded());
  f.key("enter");
  CHECK(!f.model.right_folded() && f.main.menu_.item.runs == 0);  // 펴기만 (실행 X)
  f.key("space");
  FakeItem nav{.k = "n"};
  nav.action = [&] { f.model.push(std::make_unique<FakePage>("주행")); };
  f.main.items = {&nav};
  f.tab("n");
  CHECK(!f.model.right_folded());  // 주행 탭은 따로
  f.home();
  CHECK(f.model.right_folded());  // 개요는 접힌 채 기억
}

TEST(presentation_pane_layout_columns_by_width) {
  auto l = PaneLayout::compute(160, true, true, WindowFocus::Right);
  CHECK(l.left && l.main && l.right && l.left_width + l.main_width + l.right_width + 2 == 160);
  l = PaneLayout::compute(160, false, true, WindowFocus::Right);
  CHECK(!l.left && l.right && l.main_width + l.right_width + 1 == 160);
  l = PaneLayout::compute(90, true, true, WindowFocus::Right);  // 좁음: 왼쪽은 저절로 접힌다
  CHECK(!l.left && l.main && l.right);
  l = PaneLayout::compute(90, true, true, WindowFocus::Left);  // 왼쪽에 포커스면 오른쪽 대신
  CHECK(l.left && l.main && !l.right);
  l = PaneLayout::compute(60, true, true, WindowFocus::Right);  // 아주 좁음: 오른쪽이 가운데 위에
  CHECK(!l.left && !l.main && l.right && l.right_width == 60);
  l = PaneLayout::compute(60, true, true, WindowFocus::Main);
  CHECK(!l.left && l.main && !l.right && l.main_width == 60);
}

TEST(presentation_section_cursor_folds_and_picks) {
  FoldState folds;
  CHECK(std::string(folds.marker("apps")) == "▾");
  SectionCursor cursor;
  const std::vector<SectionCursor::Section> sections = {{"apps", 2}, {"topics", 3}};
  CHECK(SectionCursor::visible(sections, folds).size() == 7);
  std::optional<SectionCursor::Position> picked;
  CHECK(cursor.on_key(Key("enter"), sections, folds, &picked) && folds.folded("apps") && !picked);  // 머리 줄 = 접기
  CHECK(std::string(folds.marker("apps")) == "▸" && SectionCursor::visible(sections, folds).size() == 5);
  cursor.on_key(Key("down"), sections, folds);  // topics 머리
  cursor.on_key(Key("down"), sections, folds);
  CHECK(cursor.on_key(Key("enter"), sections, folds, &picked) && (picked == SectionCursor::Position{1, 0}));
  CHECK(!cursor.on_key(Key("space"), sections, folds));  // 줄에서 Space 는 안 받는다
  cursor.on_key(Key("up"), sections, folds);
  CHECK(cursor.on_key(Key("space"), sections, folds) && folds.folded("topics"));
  cursor.on_key(Key("up"), sections, folds);  // 돌아 감 없이 apps 머리
  CHECK(cursor.on_key(Key("space"), sections, folds) && !folds.folded("apps"));
  CHECK(!cursor.on_key(Key("x"), sections, folds) && !cursor.on_key(Key("down"), {}, folds));
}

TEST(presentation_menu_keys_duplicates) {
  CHECK(MenuCursor::duplicates({"g", "n", "", "", "g", "s", "n", "g"}) == std::vector<std::string>({"g", "n"}));
  CHECK(MenuCursor::duplicates({"1", "2", ""}).empty());
}

TEST(presentation_key_help_without_extra) {
  const std::string text = key_help("", "");
  CHECK(text.find("  Result ") != std::string::npos && text.find("Here:") == std::string::npos);
  CHECK(text.substr(text.size() - 30).find("do not work.") != std::string::npos);
}

TEST(presentation_section_cursor_jumps_between_sections) {
  FoldState folds;
  SectionCursor cursor;
  const std::vector<SectionCursor::Section> sections = {{"apps", 2}, {"topics", 3}, {"displays", 1}};
  const auto at = [&] { const auto rows = SectionCursor::visible(sections, folds); return rows[cursor.index(rows.size())]; };
  cursor.on_key(Key("down"), sections, folds);  // apps 첫 줄
  CHECK((at() == SectionCursor::Position{0, 0}));
  cursor.on_key(Key("right"), sections, folds);
  CHECK((at() == SectionCursor::Position{1, std::nullopt}));  // topics 머리
  cursor.on_key(Key("pgdn"), sections, folds);
  cursor.on_key(Key("pgdn"), sections, folds);
  CHECK((at() == SectionCursor::Position{0, std::nullopt}));  // 마지막 다음 = 첫 묶음
  cursor.on_key(Key("down"), sections, folds);
  cursor.on_key(Key("left"), sections, folds);
  CHECK((at() == SectionCursor::Position{0, std::nullopt}));  // 줄 → 제 머리
  cursor.on_key(Key("pgup"), sections, folds);
  CHECK((at() == SectionCursor::Position{2, std::nullopt}));  // 머리 → 앞 묶음 (돌아 감)
}
