// TUI 프레임워크 시나리오: TuiDriver 로 키를 넣고 화면 글을 본다 (키를 보낸 뒤 화면만).
#include <algorithm>
#include <chrono>
#include <future>
#include <memory>
#include <optional>
#include <thread>

#include "srf_viz/tui/plugins/default_tui_plugins.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/util/i18n/language.hpp"
#include "srf_viz/core/map/layers.hpp"
#include "srf_viz/core/map/tools.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/bars/state/text_state.hpp"
#include "srf_viz/tui/menus/action_item.hpp"
#include "srf_viz/tui/menus/go_menu.hpp"
#include "srf_viz/tui/menus/info_item.hpp"
#include "srf_viz/tui/testing/tui_driver.hpp"
#include "srf_viz/tui/views/map_view.hpp"
#include "support/check.hpp"

using namespace srf_viz;
using namespace srf_viz::tui;

namespace {

class CounterPage final : public Menu {
 public:
  explicit CounterPage(Ui& ui) : Menu("카운터"), ui_(ui) {
    add<ActionItem>("1", [this] { return "하나 더 (" + std::to_string(count_) + ")"; }, [this] { ++count_; });
    add<ActionItem>("2", "지우기 확인", [this] {
      ui_.confirm({.title = "지우기", .body = {"지금 " + std::to_string(count_)}, .question = "지울까요?"}, [this](bool yes) {
        if (yes) count_ = 0;
      });
    });
    add<ActionItem>("3", "이름 바꾸기", [this] {
      ui_.input({.title = "이름", .prompt = "이름", .initial = "기본", .validate = core::not_empty("이름")},
                [this](std::optional<std::string> v) { if (v) name_ = *v; });
    });
    add<InfoItem>("쓸 수 없는 줄");
  }
  Lines center_lines() override { return {{"이름 " + name_}, {"count=" + std::to_string(count_)}}; }

 private:
  Ui& ui_;
  int count_ = 0;
  std::string name_ = "없음";
};

// 지도에서 일하는 화면: 큰 보기 없이 가운데 지도로
class MapPage final : public Page {
 public:
  MapPage() : Page("지도") {}
  bool focus_main_on_enter() const override { return true; }
};

struct Fixture {
  srf_engine::Context context;
  App app{context, {.title = "srf test"}};
  TuiDriver drive{app, 110, 34};
  Fixture() {
    app.window().main_menu().add<GoMenu>("c", "카운터", app.window(), [this] { return std::make_unique<CounterPage>(app.ui()); });
    app.window().main_menu().add<GoMenu>("g", "지도", app.window(), [this] { return std::make_unique<MapPage>(); });
  }
};

}  // namespace

TEST(tui_main_menu_lists_items_and_status) {
  Fixture f;
  CHECK(f.drive.shows("srf test"));
  CHECK(f.drive.shows(" 카운터"));  // 플러그인 항목 = 오른쪽 위 탭 (개요 메뉴에는 안 나온다)
  CHECK(!f.drive.shows("c) 카운터"));
  CHECK(f.drive.shows("Summary"));
  CHECK(f.drive.shows("No other app: this app only"));
  CHECK(f.drive.shows("local"));  // 연결 칸 (peer 없음)
  CHECK(f.drive.shows("? help"));
}

TEST(tui_a_robot_that_was_used_stays_the_target) {
  for (const bool used : {false, true}) {
    Fixture f;
    auto& apps = f.app.robots();
    apps.prefer({"b"}, "b");
    apps.seen("a");
    if (used) f.drive.press("down");
    apps.seen("b");
    CHECK(apps.targets() == std::vector<std::string>{used ? "a" : "b"});
  }
}

TEST(tui_go_menu_pushes_and_esc_backs) {
  Fixture f;
  f.drive.open_tab("c");
  CHECK(f.drive.shows("Main › 카운터"));
  f.drive.press("enter").press("enter");
  CHECK(f.drive.shows("count=2"));
  CHECK(f.drive.shows("하나 더 (2)"));
  f.drive.press("esc");
  CHECK(f.app.window().depth() == 0);
  CHECK(!f.drive.shows("Main › 카운터"));
}

TEST(tui_confirm_dialog_swallows_global_keys) {
  Fixture f;
  f.drive.open_tab("c").press("enter");  // count=1
  f.drive.press("2").press("enter");
  CHECK(f.drive.shows("지울까요?"));
  f.drive.press("q");  // 창이 떠 있으면 q 는 끝내기가 아니다
  CHECK(!f.app.window().quit_requested());
  CHECK(f.drive.shows("지울까요?"));
  f.drive.press("y");
  CHECK(f.drive.shows("count=0"));
  CHECK(!f.drive.shows("지울까요?"));
}

TEST(tui_input_dialog_validates_and_defaults) {
  Fixture f;
  f.drive.open_tab("c").press("3").press("enter");
  CHECK(f.drive.shows("empty = 기본"));
  f.drive.press("enter");  // 빈칸 = 기본값
  CHECK(f.drive.shows("이름 기본"));
  f.drive.press("3").press("enter").type("로봇 가");
  f.drive.press("backspace").press("enter");
  CHECK(f.drive.shows("이름 로봇"));
}

TEST(tui_disabled_item_toasts) {
  Fixture f;
  f.drive.open_tab("c").press("end").press("enter");
  CHECK(f.drive.shows("Not available now"));
}

TEST(tui_help_and_quit) {
  Fixture f;
  f.drive.press("?");
  CHECK(f.drive.shows("Keys (the same"));
  f.drive.press("esc");
  CHECK(!f.drive.shows("Keys (the same"));
  f.drive.press("q");
  CHECK(f.app.window().quit_requested());
}

TEST(tui_form_dialog_moves_fields_and_validates) {
  Fixture f;
  std::optional<core::FormValues> got;
  f.app.ui().form({.title = "목표",
                   .fields = {{.key = "x", .label = "x [m]", .kind = core::FormField::Kind::Number, .value = "1"},
                              {.key = "mode", .label = "방식", .kind = core::FormField::Kind::Choice, .choices = {"한 점씩", "한 번에"}},
                              {.key = "loop", .label = "반복", .kind = core::FormField::Kind::Toggle}}},
                  [&](std::optional<core::FormValues> v) { got = v; });
  CHECK(f.drive.shows("◀ 한 점씩 ▶"));
  f.drive.press("ctrl+u").type("abc").press("enter");
  CHECK(f.drive.shows("Not a number"));
  f.drive.press("ctrl+u").type("2.5").press("tab").press("right").press("tab").press("space").press("enter");
  CHECK(got && got->at("x") == "2.5" && got->at("mode") == "한 번에" && got->at("loop") == "1");
}

TEST(tui_busy_closes_with_handle) {
  Fixture f;
  {
    BusyHandle busy = f.app.ui().busy("지도 저장");
    busy.progress("1/2 보내는 중");
    CHECK(f.drive.shows("지도 저장"));
    CHECK(f.drive.shows("1/2 보내는 중"));
  }
  CHECK(!f.drive.shows("지도 저장"));
}

// 답을 기다리는 창이 떠 있는 채 닫는다: 버려진 답이 들고 있던 손잡이가 사라진 Window 를 닫지 않는다 (ASan 이 본다)
TEST(tui_closes_while_an_answer_is_waited_for) {
  core::Lifetime owner;
  std::promise<void> release;
  bool told = false;
  std::thread later;
  {
    Fixture f;
    f.app.ui().run("지도 저장", f.app.worker().run(f.app.store().dispatcher(), [held = release.get_future().share()] { held.wait(); }), owner.guard(), [&](const core::Unit&) { told = true; });
    CHECK(f.drive.shows("지도 저장"));
    later = std::thread([&] { std::this_thread::sleep_for(std::chrono::milliseconds(50)), release.set_value(); });
  }
  later.join();
  CHECK(!told);
}

TEST(tui_map_page_focuses_center_and_tools_pick) {
  Fixture f;
  srf_engine::msgs::OccupancyGrid grid;
  grid.info.width = 40;
  grid.info.height = 20;
  grid.info.resolution = 0.1;
  grid.info.origin.orientation.w = 1.0;
  grid.data.assign(800, 0);
  for (int x = 0; x < 40; ++x) grid.data[static_cast<std::size_t>(10 * 40 + x)] = 100;  // 가로 벽
  auto& slot = f.app.store().topic<srf_engine::msgs::OccupancyGrid>("map", srf_engine::QOS_LATCHED);
  srf_engine::Node pub(f.context, "pub", {{"node_diagnostics_period", 0.0}});
  pub.publish("map", grid, srf_engine::QOS_LATCHED);
  for (int i = 0; i < 200 && !slot.latest(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
  f.app.map().add_layer<core::GridLayer>("map", "지도", slot);

  f.drive.open_tab("g");
  CHECK(f.app.window().focus() == Window::Focus::Main);
  CHECK(f.drive.shows("┼"));          // 십자선
  CHECK(f.drive.shows("▀") || f.drive.shows("▄") || f.drive.shows("█"));  // 벽 (1/4 블록)
  std::optional<core::Pose2> picked;
  f.app.map().set_tool(std::make_unique<core::PoseTool>("목표", core::palette::kGoal, [&](core::Pose2 p) { picked = p; }));
  CHECK(f.drive.shows("목표"));
  f.drive.press("[").press("enter");
  CHECK(picked.has_value());
  f.drive.press("esc");  // 보기 도구에서 Esc → 오른쪽 칸으로
  CHECK(f.app.window().focus() == Window::Focus::Right);
  f.drive.press("esc");  // 오른쪽에서 Esc → 뒤로
  CHECK(f.app.window().depth() == 0);
}

TEST(tui_state_bar_focus_and_activate) {
  Fixture f;
  int opened = 0;
  f.app.window().state_bar().add<TextState>(1, [] { return std::string("진단 OK(3)"); }, [] { return core::Tone::Good; }, [&] { ++opened; });
  f.drive.press("tab").press("tab");  // 탭 줄 → 상태바
  CHECK(f.app.window().focus() == Window::Focus::States);
  f.drive.press("enter");
  CHECK(opened == 1);
  f.drive.press("esc");
  CHECK(f.app.window().focus() == Window::Focus::Right);
}

TEST(tui_tab_keys_are_unique_and_duplicates_are_reported) {
  srf_engine::Context context;
  App app(context, {.title = "t"});
  PluginRegistry registry;
  features::DefaultTuiPlugins::add_to(registry);
  for (const auto& id : registry.ids()) app.install(registry.create(id));
  CHECK(app.window().main_menu().duplicate_keys().empty());  // 기본 기능의 탭 글자는 겹치지 않는다 (지도 g · 진단 h)
  TuiDriver drive(app, 160, 45);
  CHECK(drive.shows("Map"));  // 오른쪽 탭 줄
  CHECK(drive.shows("Diagnostics"));
  CHECK(!drive.shows("주행"));  // 텔레옵은 srf-teleop 이 더할 때만
  app.window().main_menu().add<GoMenu>("g", "겹친 것", app.window(), [] { return nullptr; });
  CHECK(app.window().main_menu().duplicate_keys() == std::vector<std::string>({"g"}));
}

TEST(tui_three_columns_collapse_and_narrow) {
  Fixture f;
  f.drive.open_tab("c");
  CHECK(f.drive.shows("Overview"));  // 오른쪽 탭
  CHECK(f.drive.shows(" 카운터"));
  CHECK(f.drive.shows("▾ 카운터"));  // 오른쪽 패널 머리
  CHECK(f.drive.shows("2D map"));  // 가운데 보기 탭
  f.drive.press("space");  // 오른쪽 패널 접기
  CHECK(f.drive.shows("▸ 카운터"));
  CHECK(!f.drive.shows("하나 더"));
  f.drive.press("enter");
  CHECK(f.drive.shows("하나 더 (0)"));
  f.drive.press("]");  // 오른쪽 칸 접기 → 가운데 (지도) 만
  CHECK(!f.drive.shows("▾ 카운터") && f.app.window().focus() == Window::Focus::Main);
  f.drive.press("]");
  TuiDriver narrow(f.app, 60, 30);  // 아주 좁음: 포커스된 칸 하나만 (오른쪽이 가운데 위에 탭처럼)
  CHECK(narrow.shows("2D map") && !narrow.shows("▾ 카운터"));
  f.drive.press("tab");
  CHECK(f.app.window().focus() == Window::Focus::Right);
  CHECK(narrow.shows("▾ 카운터") && !narrow.shows("2D map"));
}

TEST(tui_multi_select_dialog) {
  srf_engine::Context context;
  tui::App app(context, {.title = "t"});
  tui::TuiDriver drive(app, 100, 30);
  std::optional<std::vector<std::size_t>> picked;
  app.ui().choose_many("함께 몰 로봇", {"pak", "pa23", "drone1"}, {false, true, false},
                       [&](std::optional<std::vector<std::size_t>> v) { picked = v; });
  CHECK(drive.shows("[x] pa23"));
  drive.press("space").press("down").press("down").press("space").press("enter");
  CHECK(picked && *picked == std::vector<std::size_t>({0, 1, 2}));  // pak 켬 · pa23 그대로 · drone1 켬
  CHECK(!app.window().navigate("robots"));  // 로봇 탭은 Apps 로 합쳤다
}

// 언어를 도중에 바꾼다 (L): 이미 만든 메뉴 · 열어 둔 화면의 글도 바로 바뀐다. 이름 (키가 아닌 글) 은 그대로
TEST(tui_language_changes_on_the_spot) {
  Fixture f;
  f.app.window().main_menu().add<GoMenu>("k", i18n::tr_later("srf-viz.common.map"), f.app.window(), [] { return nullptr; });
  CHECK(f.drive.shows("Map"));
  const auto languages = i18n::languages();
  const auto ko = std::find(languages.begin(), languages.end(), "ko");
  CHECK(ko != languages.end());
  f.drive.press("L");
  for (auto at = languages.begin(); at != ko; ++at) f.drive.press("down");
  f.drive.press("enter");
  CHECK(i18n::language() == "ko");
  CHECK(f.drive.shows("지도"));
  CHECK(f.drive.shows("요약"));
  CHECK(f.drive.shows(" 카운터"));
  i18n::set_language("en");
}
