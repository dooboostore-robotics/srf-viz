[English](tui-design.md) · 한국어

# srf-viz 터미널 뷰어 설계 (tui-design)

지금 뷰어 셋이 어떻게 나뉘는지는 [architecture.md](architecture_KO.md), 쓰는 법은 [tui.md](tui_KO.md).

srf-viz 의 **TUI (터미널)** 를 옛 CLI (Lv2_bee_Assignment tools/cli) 구조로 다시 세운 설계다. core (화면과 무관한 모델 · 표현 모델) 는 C++ 화면 누구나 쓸 수 있지만,
**Qt · Web 은 기존 화면 (옛 Qt 창 · src/web/front) 을 그대로 쓰고** 기능은 웹을 기준으로 Qt 에 더한다 (2026-12-21 결정). 터미널의 배치는 웹과 같은 세 칸 (왼쪽 목록 · 가운데 보기 탭 · 오른쪽 플러그인 탭) 이고, 아래에서 Qt · Web 이 나오는 곳은 "같은 core 를 쓸 수 있다" 는 뜻이다.
세 화면은 같은 클래스 이름과 같은 책임을 갖고, 같은 키 규약과 같은 흐름 규약을 따른다. 그리는 방법만 다르다.

모델로 삼은 것: 운영자 CLI (visualkhh/Lv2_bee_Assignment `lv2_module6/tools/cli`) 의 Component · Window · Bar · State · Dialog · View · Page · Menu · StateStore · Bus 구조.

---

## 1. 원칙

1. **한 책임 한 클래스.** 상태 보관(Store) · 토픽(TopicService) · 서비스(ServiceService) · 액션(ActionService) · 화면 틀(Window) · 부품(Component) · 창(Dialog) · 화면(Page) 을 섞지 않는다.
2. **화면은 상태를 그린 결과.** 부품은 상태(Store · Model)를 읽어 그린다. 키는 상태를 바꿀 뿐, 화면을 직접 고치지 않는다.
3. **로봇과 주고받는 것은 세 서비스로만.** 플러그인이 노드를 만들어 따로 구독하거나 화면 스레드에서 서비스를 부르지 않는다.
4. **막히지 않는다.** 서비스 호출과 목표는 작업 스레드에서 보내고 결과(Task)는 화면 스레드로 돌아온다. 누르면 바로 처리 중 표시.
5. **같은 일은 한 번만 짠다.** 지도 계산(MapGrid · Viewport · 도구 · 겹침 계산)과 기능 모델(Model)은 프레임워크를 모르는 core 에 두고, 화면마다 그리는 부분만 따로 둔다 (Bridge).
6. **화면은 얇게.** 키 규칙 · 창 상태 · 메뉴 이동 같은 로직은 core 표현 모델 (core/presentation) 에, TUI 는 그리기와 키 넘기기만.
7. **플러그인은 App 만 안다.** 플러그인은 `install(App&)` 에서 메뉴 · 상태 칸 · 경로(route) · 지도 겹침 · 도구를 더한다. Window 내부를 건드리지 않는다.

## 2. 계층

```text
┌──────────────────────────────────────────────────────────────────────────┐
│ 앱 (examples/*/viz/{tui,qt,web})   main: App 만들기 + 플러그인 고르기      │
├──────────────────────────────────────────────────────────────────────────┤
│ 플러그인 (각 라이브러리 viz/)  Plugin::install(App&) — Page · State · Layer · Tool │
├──────────────────────────────────────────────────────────────────────────┤
│ 프레임워크 (화면마다)  srf_viz::tui · srf_viz::qt · web page               │
│   App · Ui · Window · Component · Bar/MenuBar/StateBar/State · HintBar     │
│   Dialog/InputDialog/ConfirmDialog/PagerDialog/BusyDialog/FormDialog/...   │
│   Page/Menu · MenuItem/ActionItem/GoMenu/ToggleItem/InfoItem              │
│   View/MapView/TextView/TailView · MapPainter 구현                         │
├──────────────────────────────────────────────────────────────────────────┤
│ core (C++ — 프레임워크 모름)  srf_viz::core                                │
│   Signal · Dispatcher · Lifetime · Task · Worker                           │
│   TopicService · ServiceService · ActionService · Goal                     │
│   Store · TopicSlot · Rate · Robots · Navigator · Params · Key             │
│   map: MapGrid · Viewport · Layer · MapPainter · MapTool · MapScene        │
│   models: DiagnosticsModel · AppsModel · TopicsModel · LogModel …              │
├──────────────────────────────────────────────────────────────────────────┤
│ srf-engine (Context · Node · 토픽 · 서비스)                                │
└──────────────────────────────────────────────────────────────────────────┘
```

Web 은 기존 웹 화면 (`src/web/front`) · 게이트웨이 (C++ `srf_viz::web`) 를 그대로 쓴다.

## 3. 공용 클래스 (core)

| 클래스 | 책임 | 패턴 |
|---|---|---|
| `App` | 조립 루트. Store · 세 서비스 · Robots · Navigator · Ui · Window · 플러그인을 만들고 잇는다. 플러그인에 주는 유일한 입구 | Composition Root · Facade · Mediator |
| `Store` | 구독한 최신 값 보관. 같은 토픽은 한 번만 구독하고 `TopicSlot<T>` 를 나눠 준다. 로봇(출처)별로 따로 보관 | Repository · Flyweight · Observer |
| `TopicSlot<T>` | 토픽 하나의 최신 값(로봇별) · 받은 빈도(`Rate`) · 판(version) · `changed` 신호 | Observer |
| `Robots` | 붙은 로봇(App) 목록 · 대상(focus) · App id → "이름#id" (app_label) | Observer |
| `TopicService` | 토픽. `subscribe` (Store 의 `TopicSlot`) · `publish` (기준 ★ 에게, `app` 을 적으면 그 App) · `publish_to_targets`. 몰기는 `DriveChannel` | Gateway |
| `ServiceService` | `call_service` · `call_service_to_targets`. 답은 `Task`. `read` 가 답을 화면이 쓸 값으로 바꾸거나, 거절된 까닭을 던진다 | Command · Gateway |
| `ActionService` | `send_goal` (`Task<Goal>`: 받아들였나) · `cancel_goal` · `cancel_goal_to_targets` · `start_by` (서비스로 움직이는 일) · `stop_by` (다른 길로 멈추는 일). 취소는 앞의 호출을 기다리지 않고, 로봇을 움직이는 일 가운데 아직 안 나간 것은 버린다 | Command · Gateway |
| `Goal` | 보낸 목표 하나. `accepted` · `result` (따로 오는 `Task`) · `cancel`. 진행은 화면 스레드로 온다 | Proxy |
| `Task<T>` | 작업 스레드에서 도는 일 하나의 결과. `then` 콜백은 화면 스레드에서, 주인이 사라졌으면 부르지 않는다 | Future/Promise |
| `Navigator` | 이름으로 화면 열기 `navigate("map", {mode: "goal"})`. 플러그인이 경로를 등록 | Registry · Factory Method |
| `Ui` | 창 띄우기 입구: `confirm` · `input` · `form` · `select` · `pager` · `busy` · `toast` | Facade |
| `Window` | 화면 틀: 머리 줄 · TopStateBar · 왼쪽(`SidePanel`: 토픽 · App · 겹침) · 가운데(보기 탭: 지도 + Page 의 `main_view()`) · 오른쪽(플러그인 탭 · Page 의 메뉴와 상태) · HintBar. Page 쌓기(뒤로 · 메인), 창 쌓기(modal), 포커스 고리(Tab), 키 분배 | Composite · Chain of Responsibility · Mediator |
| `Component` | 화면 부품 최상위 부모: `focusable` · `hints()` · `on_key(Key)` · `activate()` · 그리기 | Composite |
| `Bar` → `MenuBar` · `StateBar` · `HintBar` | 막대 | Template Method |
| `State` | 상태바 한 칸: `text()` · `tone()` (빈 글 = 안 보임). focusable 칸은 Enter 로 `navigate` | Template Method |
| `Dialog` → `InputDialog` · `ConfirmDialog` · `SelectDialog` · `MultiSelectDialog` · `PagerDialog` · `BusyDialog` · `FormDialog` | 모달 창. 기반이 틀 · 크기 · 키 루프 · 결과 전달, 하위가 `content()` · `on_key()` · `on_tick()` 만 | Template Method |
| `Page` → `Menu` | 화면 하나. `title()` · `menu()` (오른쪽 메뉴) · `status()` (그 아래 상태) · `main_view()` (가운데 큰 보기, 없으면 지도) · `on_enter/on_leave` | Template Method |
| `MenuItem` → `ActionItem` · `GoMenu` · `ToggleItem` · `InfoItem` | 메뉴 한 줄: `key` · `label()` · `visible()` · `enabled()` · `activate()` | Command |
| `View` → `MapView` · `TextView` · `TailView` | 포커스 가능한 큰 부품 | Composite |
| `MapView` | core `MapScene` (MapGrid · Viewport · Layer 들 · 지금 MapTool) 을 화면의 `MapPainter` 로 그린다 | Bridge · Strategy(도구) |
| `Plugin` | `info()` · `install(App&)` · `uninstall()` | Plugin · Abstract Factory(Registry) |

### 3.1 지도 (core/map) — 세 화면이 같은 계산을 쓴다

| 클래스 | 책임 |
|---|---|
| `MapGrid` | OccupancyGrid → 칸 종류 (UNKNOWN < FREE < OCC) · **벽 우선 피라미드** (2×2 를 max 로 합침 → 멀리 줄여도 가는 벽이 남는다) |
| `Viewport` | 중심 · 배율 (`scale` = 화면 한 단위의 미터) · 그 배율에 쓸 피라미드 단계 `level()` · fit · to_screen / to_world · pan · zoom |
| `Layer` (추상) → `GridLayer` · `CostmapLayer` · `PathLayer` · `ScanLayer` · `FrameLayer` · `PoseListLayer` · `PolygonLayer` | 겹침 하나. `draw(MapPainter&)` — 화면을 모른다 |
| `MapPainter` (추상) | `grid` · `costmap` · `line` · `polyline` · `polygon` · `dot` · `arrow` · `text` · `crosshair`. 지금 구현은 TUI 의 `TuiMapPainter` (1/4 블록 + 점자) 하나다 |
| `MapTool` (추상) → `ViewTool` (기본) · `PoseTool` · `WaypointTool` · `PointTool` · `PolygonTool` · `BrushTool` | 지금 지도에서 키 · 포인터가 하는 일 (State/Strategy). 결과는 콜백 (`on_pose(x, y, yaw)` …) |
| `MapScene` | 위를 묶은 것 (Composite of Layer) · 로봇 따라가기 · 십자선 |

한 지도 화면을 **도구와 콜백으로** 여러 쓰임에 쓴다 (보기 · 목표 · initialpose · 경유점 · 마커 · 영역 · 지도 편집). 쓰임마다 화면을 새로 만들지 않는다.

## 4. 키 규약 (TUI — WindowModel 이 강제)

| 어디서 | 키 |
|---|---|
| 어디서나 | `Tab` / `Shift+Tab` 포커스 고리 (왼쪽 → 가운데 → 오른쪽 → 그 탭 줄 → 상태바. 탭 줄에서는 `←` `→` 로 옆 탭을 열고 `Enter` 로 들어간다) · `b` 뒤로 · `[` / `]` 왼쪽 / 오른쪽 칸 접기 · `<` / `>` 가운데 보기 바꾸기 · `Ctrl+W` / `Ctrl+T` 보기 닫기 / 다시 열기 · `r` 로봇 따라가기 · `t` 대상 고르기 · `Ctrl+L` 전부 다시 그리기 · `?` 도움말 · `q` 종료 |
| 왼쪽 | `↑↓` 이동 · `Enter` 열기 (묶음 머리에서는 접고 펴기) · `Esc` 오른쪽으로 |
| 오른쪽 (메뉴) | `↑↓` 이동 · `Enter` 실행 · 항목 키(숫자 · 글자) · `Space` 패널 접기 · `Esc` / `←` / `b` 뒤로 |
| 가운데 부품 | 부품이 먼저 받는다 (예: 지도 ↑↓←→ 이동 · +/- 확대 · f 전체 · 숫자 겹침 켜고 끄기 · Enter 찍기). 못 받은 키 중 Esc 는 오른쪽으로 |
| 상태바 | `←→` 칸 · `Enter` 열기 · `Esc` 오른쪽으로 |
| 확인창 | `y` 예 · `n` / `Esc` 아니오 · `Enter` 기본값 |
| 입력창 · 폼 | `Enter` 확인 (검증 실패면 창 안에 사유) · `Esc` 취소 · 폼은 `Tab`/`↑↓` 칸 이동. **입력 중에는 전역 키가 먹지 않는다** |
| 결과창 | `↑↓` `PgUp` `PgDn` 스크롤 · `Enter` / `Esc` 닫기 |

키 이름은 core `Key` 하나로 (`"up"` `"enter"` `"esc"` `"tab"` `"a"` …).

## 5. 흐름 규약

- **화면 이동은 Window 의 Page 쌓기로만.** `window.push(page)` · `back()` · `home()`. GoMenu 는 push, Esc 는 back.
- **결정 전에 알아야 할 것은 확인창 body 에.** `ui.confirm({title, body, default_yes}, cb)`.
- **값 검사는 InputDialog/FormDialog 의 validate 로.** 사유 글을 돌려주면 창이 닫히지 않고 사유를 보인다.
- **취소는 아무것도 하지 않는다** (출력도 없음).
- **처리 중 표시.** `call_service(...)` 처럼 기다리는 명령은 `ui.busy(label)` 와 함께 — 몇 초 걸려도 눌린 것을 안다. 결과/실패는 `ui.toast` 또는 결과창.
- **실행 결과 글이 여러 줄이면 결과창(pager).**
- 상태바는 창이 떠 있어도 계속 갱신된다.

## 6. 스레드

- 엔진 콜백 스레드: `TopicSlot` 에 값을 넣고 판(version)을 올린다. `changed` 는 `Dispatcher` 로 화면 스레드에 한 번만 (몰아서) 보낸다.
- 작업 스레드 (`Worker`, App 소유. 취소는 `ActionService` 가 따로 가진 것): 서비스 호출 등 막히는 일. 목표는 받아들일 때까지만 스레드를 쥐고, 끝은 `GoalWatch` 가 되묻는다. 결과는 `Dispatcher` 로 화면 스레드에. **떼어 둔(detached) 스레드는 없다** — 주인이 사라질 때 끝나길 기다린다.
- 화면 스레드: 모든 Component · Dialog · Page · Model 의 화면 쪽 상태. `Lifetime` 토큰으로 사라진 주인에게 결과를 보내지 않는다.
- `Dispatcher` 구현은 `QueueDispatcher` 하나다: TUI 는 화면을 한 번 그릴 때마다 (0.1 초 · 키 하나) `App::tick()` 이 `drain()` 하고, 시험은 직접 `drain()` 한다. Qt 는 `Dispatcher` 를 쓰지 않고 `qt/background.hpp` 가 `QMetaObject::invokeMethod(…, Qt::QueuedConnection)` 로 돌려준다.

## 7. 플러그인

```cpp
#include "core/navigation_model.hpp"  // srf-nav 의 viz/ (srf_nav::viz_core · srf_nav::viz_tui)
#include "tui/navigation_page.hpp"
#include "srf_viz/core/map/layers.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/bars/state/text_state.hpp"
#include "srf_viz/tui/menus/go_menu.hpp"

namespace core = srf_viz::core;
namespace tui = srf_viz::tui;
using srf_nav::viz::NavigationModel, srf_nav::viz::NavigationPage;

class NavigationPlugin final : public tui::Plugin {
 public:
  tui::PluginInfo info() const override { return {"navigation", tr("my_repo.nav.navigation")}; }
  void install(tui::App& app) override {
    model_ = std::make_unique<NavigationModel>(app.topics(), app.actions());             // core 모델 (화면을 모른다)
    app.navigator().route("navigation", [&app, this](const core::Params&) { return std::make_unique<NavigationPage>(app, *model_); });
    app.window().main_menu().add<tui::GoMenu>("n", i18n::tr_later("my_repo.nav.navigation"), app.window(), [&app] { return app.navigator().make("navigation"); });
    app.window().state_bar().add<tui::TextState>(1, [this] { return model_->goal_text(); });  // 상태 칸
    app.map().add_layer<core::PathLayer>("plan", i18n::tr_later("my_repo.nav.plan"), app.topics().subscribe<srf_engine::msgs::Path>("plan"), app.frames(), core::palette::kPlan);  // 지도 겹침
  }

 private:
  std::unique_ptr<NavigationModel> model_;
};
```

플러그인 한 묶음 = **core 모델 하나** (`<lib>/viz/core/`) + 화면마다 Page/State/Layer (`viz/{tui,qt,web}/`).
모델이 구독 · 명령 · 계산을 갖고, 화면 쪽은 그리기와 키만 갖는다 (MVVM).

## 8. 디렉터리 · 파일 규칙

**클래스 하나 = 파일 하나** (옛 CLI `dialog/<이름>_dialog.py` · `bars/state/<이름>_state.py` 와 같은 규칙).
그 클래스만 쓰는 작은 값 구조체 (Spec · Options · Item · Event) 는 그 클래스 파일에 같이 둔다.
`layers.hpp` · `tools.hpp` 처럼 여러 헤더를 한 번에 include 하는 **모음 헤더**만 예외다 (클래스를 정의하지 않는다).

> 범위: 이 객체 모델 (Component · Window · Dialog · Page …) 로 다시 짠 것은 **TUI** 다. Qt · Web 은 옛 화면 (옛 Qt 창 · src/web/front) 모양을 그대로 쓴다.
> 화면 모양과 무관한 규칙 (창 키 처리 · 메뉴 이동 · 화면 틀 키 나누기 · 플러그인 등록부) 은 `core/presentation` 에 있어, 다른 화면이 같은 규칙을 쓸 때 그대로 가져다 쓴다.

```text
include/srf_viz/core/
  dispatcher · queue_dispatcher · connection · signal · lifetime · worker · result · task · promise
  key · params · rate · robots · slot_base · topic_slot · topic_inbox · store · bus · navigator · frames · static_transforms · tone · ui_spec · trail · app_label
  point_boxes · block_mesh · splats · hole_fill · fill_choice · time_chart      3D · 그래프 계산 (Qt 와 srf-map 의 Qt 패널이 쓴다)
  map/     geometry · pyramid · grid_frame · map_grid · cost_grid · center_snap · viewport · layer · map_painter · map_tool · map_scene
           layers/ grid_layer · costmap_layer · path_layer · scan_layer · frame_layer · pose_list_layer · polygon_layer
           tools/  tool_support · view_tool · pose_tool · waypoint_tool · point_tool · polygon_tool · brush_tool
  models/  diagnostics/ diagnostics_source · raw_diagnostics · aggregated_diagnostics · app_diagnostics · diagnostics_row · diagnostics_model · device_status
           apps/        app_card · app_clock · app_detail · apps_format · link_history · apps_model
           topics/      topic_catalog · topic_probe · topic_choice · topic_detail · stats_text · pretty_json · topics_model
           log/         log_entry · log_buffer · log_filter · log_model (TopicInbox 로 rosout 을 다 받는다)
           map/         map_layer_set
  presentation/                         화면 모름 Presentation Model — 화면은 이것을 그리기만 한다
           line (Line · Lines) · figure (Progress · Flow · Wave · Lights · Journey) · ui_port (UiPort: 화면 Ui 가 구현하는 창 띄우기 약속) · plugin_info · plugin_registry<Plugin>
           dialogs/ dialog_model · line_editing (UTF-8 한 줄 고치기) · confirm_dialog_model · input_dialog_model · select_dialog_model
                    multi_select_dialog_model · pager_dialog_model · busy_dialog_model · form_dialog_model
           menus/   menu_cursor (↑↓ · 숫자 이어 치기 · 항목 키) · menu_entry (모델이 내는 메뉴 줄 설명) · section_cursor · fold_state (접기)
           pages/   main_menu_model
           window/  window_focus · pane_layout (세 칸의 폭) · key_help · page_stack<Page> (오른쪽에 쌓인 화면) · view_tabs<Page> (가운데 보기 탭, 닫은 것) · dialog_stack<Dialog> · next_in · window_model<Page, Dialog, Component> (이것들을 묶는다: Tab 고리 · 키 나누기 · 미뤄 둔 바꾸기)
include/srf_viz/tui/
  component · style · app · window · ui · busy_handle · background · fill_ask · plugin · plugin_registry (= core::PluginRegistry<tui::Plugin>)
  terminal (FTXUI 어댑터) · frame_patch (바뀐 칸만 쓰기)
  bars/    bar · hint_bar
           menu/  menu_bar
           state/ state · text_state · connection_state · app_state · topic_rate_state · state_bar · top_state_bar
  menus/   menu_item · action_item · go_menu · toggle_item · info_item · menu
  pages/   page · main_menu          panels/  side_panel (왼쪽 칸) · section (그 안의 묶음)
  dialog/  dialog · confirm_dialog · input_dialog · select_dialog · multi_select_dialog · pager_dialog · busy_dialog · form_dialog
  views/   view · text_view · tail_view · map_view · figure_view          painter/ tui_map_painter          testing/ tui_driver
  launch/  launch_options · command_line · stderr_redirect · launcher (srf_viz_tui 의 main 이 쓴다)
src/tui/plugins/<이름>/      srf-viz 기본 플러그인 — 플러그인마다 core 모델 (include/srf_viz/core/models/<기능>) + TUI 화면
  topics   topics_page · topics_section · topics_plugin              log     log_page · log_alert_state · log_plugin
  diagnostics diagnostics_page · diagnostic_item · diag_state · diagnostics_plugin
  apps     apps_page · apps_section · app_item · app_detail_page · apps_plugin
  map      map_page · map_plugin
tests/  core/ (단위 — test_presentation = 창 · 메뉴 · 화면 틀 규칙의 기준) · tui/ (헤드리스 시나리오 — 그리기 · 바꾸기만) · qt/ · test_web.cpp · test_*.mjs (웹의 JS, node) · support/
```

### 표현 계층 (Presentation Model ↔ TUI View)

규칙은 core 모델 한 곳, TUI 클래스는 그 모델을 그리고 FTXUI 입력을 `core::Key` 로 바꿔 넘기기만 한다 (MVVM).

```text
core/presentation (규칙 · 상태)                   tui (그리기 · 입력 바꾸기)
 DialogModel  on_key → Continue/Close           Dialog  (Template Method: 틀 · 제목 · 바닥 안내 → 하위 content())
  ├─ ConfirmDialogModel                          ├─ ConfirmDialog       하위 View 는 자기 모델을 멤버로 갖고
  ├─ InputDialogModel ─┐ line_editing            ├─ InputDialog         content(width) 만 짠다
  ├─ FormDialogModel ──┘                         ├─ FormDialog
  ├─ SelectDialogModel · MultiSelectDialogModel  ├─ SelectDialog · MultiSelectDialog
  └─ PagerDialogModel · BusyDialogModel          └─ PagerDialog · BusyDialog
 MenuCursor                                      MenuBar     (보이는 항목 키를 넘기고 고른 줄을 그린다)
 MenuEntry  ← MainMenuModel                      Page::add_entries → ActionItem · InfoItem
 MainMenuModel  center_lines                     MainMenu (Menu)
 WindowModel<Page, Dialog, Component>            Window      (배치 · 머리 줄 · 맨 위 창 겹쳐 그리기)
 key_help                                        (WindowModel 이 도움말 PagerDialog 를 Frontend.pager 로 연다)
 UiPort  ←  core 모델이 창을 띄울 때               Ui : UiPort (confirm · input · … · busy · run)
 PluginRegistry<Plugin> · PluginInfo             tui::PluginRegistry · tui::PluginInfo (별칭)
```

### Component 계층 (옛 CLI op/component.py)

```text
Component  focusable · hints · on_key · activate · render
 ├─ MenuItem → ActionItem · GoMenu · ToggleItem · InfoItem      activate() = 실행 (Command) · render() = 자기 줄
 ├─ State → TextState · ConnectionState · RobotState · TopicRateState   activate() = 칸 열기 · render() = 자기 칸
 ├─ Bar → MenuBar · StateBar → TopStateBar · HintBar            자식을 늘어놓기만 (Composite)
 ├─ View → TextView · TailView · MapView
 └─ Dialog → Confirm · Input · Select · MultiSelect · Pager · Busy · Form · (라이브러리) 텔레옵 창 …   — 각자 core 모델을 그린다
Page → Menu → MainMenu · (기능 화면)                 Window (→ core::WindowModel) 가 쌓는다
```

텔레옵 (키 → 속도 모델 · 창 · 플러그인) 은 [srf-teleop](https://github.com/dooboostore-robotics/srf-teleop) 의 `viz/` 에 있다.

## 9. 시험

- core: Store(같은 토픽 한 번 구독 · 로봇별 값) · Task(화면 스레드 전달 · 주인 사라짐) · MapGrid 피라미드 · Viewport 왕복 · 도구.
- TUI: `TuiDriver` 가 Window 에 키를 넣고 화면 글(헤드리스 `ftxui::Screen`)에서 기대 글을 찾는다 — 키를 보낸 **뒤**의 화면만 본다.
- Qt: `tests/qt/test_qt.cpp`. Web: `tests/test_web.cpp` (게이트웨이) 와 `tests/test_*.mjs` (JS 계산, 노드가 있을 때).
- 가짜 로봇: 시험은 엔진 Context 하나에 가짜 토픽 · 서비스를 띄워 붙는다.