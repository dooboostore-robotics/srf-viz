# srf-viz 구조 (architecture)

srf-viz 의 **TUI (터미널)** 를 옛 CLI (Lv2_bee_Assignment tools/cli) 구조로 다시 세운 설계다. core (화면과 무관한 모델 · 표현 모델) 는 C++ 화면 누구나 쓸 수 있지만,
**Qt · Web 은 기존 화면 (옛 Qt 창 · www/index.html) 을 그대로 쓰고** 기능은 웹을 기준으로 Qt 에 더한다 (2026-12-21 결정). 아래에서 Qt · Web 이 나오는 곳은 "같은 core 를 쓸 수 있다" 는 뜻일 뿐, 같은 화면 구조로 만든다는 뜻이 아니다.
세 화면은 같은 클래스 이름과 같은 책임을 갖고, 같은 키 규약과 같은 흐름 규약을 따른다. 그리는 방법만 다르다.

모델로 삼은 것: 운영자 CLI (visualkhh/Lv2_bee_Assignment `lv2_module6/tools/cli`) 의 Component · Window · Bar · State · Dialog · View · Page · Menu · StateStore · Bus 구조.

---

## 1. 원칙

1. **한 책임 한 클래스.** 상태 보관(Store) · 명령(Bus) · 화면 틀(Window) · 부품(Component) · 창(Dialog) · 화면(Page) 을 섞지 않는다.
2. **화면은 상태를 그린 결과.** 부품은 상태(Store · Model)를 읽어 그린다. 키는 상태를 바꿀 뿐, 화면을 직접 고치지 않는다.
3. **구독은 Store 한 곳, 명령은 Bus 한 곳.** 플러그인이 노드를 만들어 따로 구독하거나 화면 스레드에서 서비스를 부르지 않는다.
4. **막히지 않는다.** 서비스 호출은 Bus 가 작업 스레드에서 돌리고 결과(Task)는 화면 스레드로 돌아온다. 누르면 바로 처리 중 표시.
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
│ 프레임워크 (화면마다)  srf_viz::tui · srf_viz::qt · www/js                 │
│   App · Ui · Window · Component · Bar/MenuBar/StateBar/State · HintBar     │
│   Dialog/InputDialog/ConfirmDialog/PagerDialog/BusyDialog/FormDialog/...   │
│   Page/Menu · MenuItem/ActionItem/GoMenu/ToggleItem/InfoItem              │
│   View/MapView/SceneView/ArmView · MapPainter 구현                         │
├──────────────────────────────────────────────────────────────────────────┤
│ core (C++ — 프레임워크 모름)  srf_viz::core                                │
│   Signal · Dispatcher · Lifetime · Task · Worker                           │
│   Store · TopicSlot · Rate · Robots · Bus · Navigator · Params · Key       │
│   map: MapGrid · Viewport · Layer · MapPainter · MapTool · MapScene        │
│   models: TeleopModel · DiagnosticsModel · AppsModel · TopicsModel · LogModel … │
├──────────────────────────────────────────────────────────────────────────┤
│ srf-engine (Context · Node · 토픽 · 서비스)                                │
└──────────────────────────────────────────────────────────────────────────┘
```

Web 은 기존 www/app.js · 게이트웨이 (C++ `srf_viz::web`) 를 그대로 쓴다.

## 3. 공용 클래스 (core)

| 클래스 | 책임 | 패턴 |
|---|---|---|
| `App` | 조립 루트. Store · Bus · Robots · Navigator · Ui · Window · 플러그인을 만들고 잇는다. 플러그인에 주는 유일한 입구 | Composition Root · Facade · Mediator |
| `Store` | 구독한 최신 값 보관. 같은 토픽은 한 번만 구독하고 `TopicSlot<T>` 를 나눠 준다. 로봇(출처)별로 따로 보관 | Repository · Flyweight · Observer |
| `TopicSlot<T>` | 토픽 하나의 최신 값(로봇별) · 받은 빈도(`Rate`) · 판(version) · `changed` 신호 | Observer |
| `Robots` | 붙은 로봇(App) 목록 · 대상(focus) · App id → "이름#id" (app_label) | Observer |
| `Bus` | 모든 명령. 발행(publisher 캐시) · 서비스 호출(`Task<T>`) · 파라미터 · 컨트롤러 전환. 대상 로봇에게 보낸다 | Command · Gateway · Flyweight |
| `Task<T>` | 작업 스레드에서 도는 일 하나의 결과. `then` 콜백은 화면 스레드에서, 주인이 사라졌으면 부르지 않는다 | Future/Promise |
| `Navigator` | 이름으로 화면 열기 `navigate("map", {mode: "goal"})`. 플러그인이 경로를 등록 | Registry · Factory Method |
| `Ui` | 창 띄우기 입구: `confirm` · `input` · `form` · `select` · `pager` · `busy` · `toast` | Facade |
| `Window` | 화면 틀: TopStateBar · MenuBar(왼쪽) · 가운데(Page 의 center) · HintBar. Page 쌓기(뒤로 · 메인), 창 쌓기(modal), 포커스 고리(Tab), 키 분배 | Composite · Chain of Responsibility · Mediator |
| `Component` | 화면 부품 최상위 부모: `focusable` · `hints()` · `on_key(Key)` · `activate()` · 그리기 | Composite |
| `Bar` → `MenuBar` · `StateBar` · `HintBar` | 막대 | Template Method |
| `State` | 상태바 한 칸: `text()` · `tone()` (빈 글 = 안 보임). focusable 칸은 Enter 로 `navigate` | Template Method |
| `Dialog` → `InputDialog` · `ConfirmDialog` · `SelectDialog` · `PagerDialog` · `BusyDialog` · `FormDialog` · `TeleopDialog` | 모달 창. 기반이 틀 · 크기 · 키 루프 · 결과 전달, 하위가 `content()` · `on_key()` · `on_tick()` 만 | Template Method |
| `Page` → `Menu` | 화면 하나. `title()` · `items()` (왼쪽 메뉴) · `center()` (가운데 부품) · `on_enter/on_leave` | Template Method |
| `MenuItem` → `ActionItem` · `GoMenu` · `ToggleItem` · `InfoItem` | 메뉴 한 줄: `key` · `label()` · `visible()` · `enabled()` · `run()` | Command |
| `View` → `MapView` · `SceneView` · `ArmView` · `TextView` · `TableView` | 포커스 가능한 큰 부품 | Composite |
| `MapView` | core `MapScene` (MapGrid · Viewport · Layer 들 · 지금 MapTool) 을 화면의 `MapPainter` 로 그린다 | Bridge · Strategy(도구) |
| `Plugin` | `info()` · `install(App&)` · `uninstall()` | Plugin · Abstract Factory(Registry) |

### 3.1 지도 (core/map) — 세 화면이 같은 계산을 쓴다

| 클래스 | 책임 |
|---|---|
| `MapGrid` | OccupancyGrid → 칸 종류 (UNKNOWN < FREE < OCC) · **벽 우선 피라미드** (2×2 를 max 로 합침 → 멀리 줄여도 가는 벽이 남는다) |
| `Viewport` | 중심 · 확대 단계 k (scale = res·2^k) · fit · to_screen / to_world · pan · zoom |
| `Layer` (추상) → `GridLayer` · `CostmapLayer` · `PathLayer` · `PoseLayer` · `PointsLayer` · `PolygonLayer` · `FrameLayer` · `CursorLayer` | 겹침 하나. `draw(MapPainter&, const Viewport&)` — 화면을 모른다 |
| `MapPainter` (추상) | `cell` · `line` · `polyline` · `dot` · `arrow` · `polygon` · `label`. TUI: 1/4 블록 + 점자 · Qt: QPainter · Web: Canvas2D | 
| `MapTool` (추상) → `PanTool` · `PoseTool` · `GoalTool` · `WaypointTool` · `PointTool` · `PolygonTool` · `BrushTool` | 지금 지도에서 키 · 포인터가 하는 일 (State/Strategy). 결과는 콜백 (`on_pose(x, y, yaw)` …) |
| `MapScene` | 위를 묶은 것 (Composite of Layer) · 로봇 따라가기 · 십자선 |

한 지도 화면을 **도구와 콜백으로** 여러 쓰임에 쓴다 (보기 · 목표 · initialpose · 경유점 · 마커 · 영역 · 지도 편집). 쓰임마다 화면을 새로 만들지 않는다.

## 4. 키 규약 (TUI — WindowModel 이 강제)

| 어디서 | 키 |
|---|---|
| 어디서나 | `Tab` / `Shift+Tab` 포커스 고리 (메뉴 → 가운데 → 상태바) · `q` 종료(TUI) · `?` 도움말 |
| 메뉴 | `↑↓` 이동 · `Enter` 실행 · 항목 키(숫자 · 글자) 포커스 · `Esc` / `←` / `b` 뒤로 · `m` 메인 · `r` 새로고침 |
| 가운데 부품 | 부품이 먼저 받는다 (예: 지도 ↑↓←→ 이동 · +/- 확대 · Enter 찍기). 못 받은 키 중 Esc 는 메뉴로 |
| 상태바 | `←→` 칸 · `Enter` 열기 · `Esc` 메뉴로 |
| 확인창 | `y` 예 · `n` / `Esc` 아니오 · `Enter` 기본값 |
| 입력창 · 폼 | `Enter` 확인 (검증 실패면 창 안에 사유) · `Esc` 취소 · 폼은 `Tab`/`↑↓` 칸 이동. **입력 중에는 전역 키가 먹지 않는다** |
| 결과창 | `↑↓` `PgUp` `PgDn` 스크롤 · `Enter` / `Esc` 닫기 |

키 이름은 core `Key` 하나로 (`"up"` `"enter"` `"esc"` `"tab"` `"a"` …).

## 5. 흐름 규약

- **화면 이동은 Window 의 Page 쌓기로만.** `window.push(page)` · `back()` · `home()`. GoMenu 는 push, Esc 는 back.
- **결정 전에 알아야 할 것은 확인창 body 에.** `ui.confirm({title, body, default_yes}, cb)`.
- **값 검사는 InputDialog/FormDialog 의 validate 로.** 사유 글을 돌려주면 창이 닫히지 않고 사유를 보인다.
- **취소는 아무것도 하지 않는다** (출력도 없음).
- **처리 중 표시.** `bus.call(...)` 처럼 기다리는 명령은 `ui.busy(label)` 와 함께 — 몇 초 걸려도 눌린 것을 안다. 결과/실패는 `ui.toast` 또는 결과창.
- **실행 결과 글이 여러 줄이면 결과창(pager).**
- 상태바는 창이 떠 있어도 계속 갱신된다.

## 6. 스레드

- 엔진 콜백 스레드: `TopicSlot` 에 값을 넣고 판(version)을 올린다. `changed` 는 `Dispatcher` 로 화면 스레드에 한 번만 (몰아서) 보낸다.
- 작업 스레드 (`Worker`, Bus 소유): 서비스 호출 등 막히는 일. 결과는 `Dispatcher` 로 화면 스레드에. **떼어 둔(detached) 스레드는 없다** — Bus 가 사라질 때 끝나길 기다린다.
- 화면 스레드: 모든 Component · Dialog · Page · Model 의 화면 쪽 상태. `Lifetime` 토큰으로 사라진 주인에게 결과를 보내지 않는다.
- `Dispatcher` 구현: TUI = `ScreenInteractive::Post` · Qt = `QMetaObject::invokeMethod(…, Qt::QueuedConnection)` · 시험 = 직접 큐.

## 7. 플러그인

```cpp
class NavigationPlugin final : public srf_viz::tui::Plugin {        // qt::Plugin 도 같은 모양
 public:
  PluginInfo info() const override { return {"navigation", "내비게이션"}; }
  void install(App& app) override {
    model_ = std::make_unique<srf_nav::viz::NavigationModel>(app.store(), app.bus());   // core 모델 (화면 셋이 공유)
    app.window().main_menu().add<GoMenu>("n", "내비게이션", [&app, this] { return std::make_unique<NavigationPage>(app, *model_); });
    app.window().state_bar().add<GoalState>(1, *model_);                                // 상태 칸
    app.map().add_layer<PathLayer>("plan", app.store().topic<msgs::Path>("plan"));       // 지도 겹침
    app.navigator().route("nav.goal", [&](const Params& p) { return std::make_unique<GoalPage>(app, *model_, p); });
  }
};
```

플러그인 한 묶음 = **core 모델 하나** (`<lib>/viz/model/`) + 화면마다 Page/State/Layer (`viz/{tui,qt,web}/`).
모델이 구독 · 명령 · 계산을 갖고, 화면 쪽은 그리기와 키만 갖는다 (MVVM).

## 8. 디렉터리 · 파일 규칙

**클래스 하나 = 파일 하나** (옛 CLI `dialog/<이름>_dialog.py` · `bars/state/<이름>_state.py` 와 같은 규칙).
그 클래스만 쓰는 작은 값 구조체 (Spec · Options · Item · Event) 는 그 클래스 파일에 같이 둔다.
`layers.hpp` · `tools.hpp` 처럼 여러 헤더를 한 번에 include 하는 **모음 헤더**만 예외다 (클래스를 정의하지 않는다).

> 범위: 이 객체 모델 (Component · Window · Dialog · Page …) 로 다시 짠 것은 **TUI** 다. Qt · Web 은 옛 화면 (옛 Qt 창 · www/index.html) 모양을 그대로 쓴다.
> 화면 모양과 무관한 규칙 (창 키 처리 · 메뉴 이동 · 화면 틀 키 나누기 · 플러그인 등록부) 은 `core/presentation` 에 있어, 다른 화면이 같은 규칙을 쓸 때 그대로 가져다 쓴다.

```text
include/srf_viz/core/
  dispatcher · queue_dispatcher · connection · signal · lifetime · worker · result · task · promise
  key · params · rate · robots · slot_base · topic_slot · topic_inbox · store · bus · navigator · frames · static_transforms · tone · ui_spec
  map/     geometry · pyramid · grid_frame · map_grid · cost_grid · center_snap · viewport · layer · map_painter · map_tool · map_scene
           layers/ grid_layer · costmap_layer · path_layer · scan_layer · frame_layer · pose_list_layer · polygon_layer
           tools/  tool_support · view_tool · pose_tool · waypoint_tool · point_tool · polygon_tool · brush_tool
  models/  teleop/      teleop_command · teleop_profile · ground_profile · drone_profile · teleop_model · teleop_sender · teleop_channel
                        teleop_dialog_model (텔레옵 창 키 · 보내기 · 정지) · teleop_target_picker (함께 몰 로봇 — UiPort 로)
           diagnostics/ diagnostics_source · raw_diagnostics · aggregated_diagnostics · robot_diagnostics · diagnostics_row · diagnostics_model
           apps/        app_card · app_detail · apps_format · link_history · apps_model
           topics/      topic_catalog · topic_probe · pretty_json · topics_model
           log/         log_entry · log_buffer · log_filter · log_model (TopicInbox 로 rosout 을 다 받는다)
           map/         map_layer_set
  presentation/                         화면 모름 Presentation Model — 화면은 이것을 그리기만 한다
           line (Line · Lines) · ui_port (UiPort: 화면 Ui 가 구현하는 창 띄우기 약속) · plugin_info · plugin_registry<Plugin>
           dialogs/ dialog_model · line_editing (UTF-8 한 줄 고치기) · confirm_dialog_model · input_dialog_model · select_dialog_model
                    multi_select_dialog_model · pager_dialog_model · busy_dialog_model · form_dialog_model
           menus/   menu_cursor (↑↓ · 숫자 이어 치기 · 항목 키) · menu_entry (모델이 내는 메뉴 줄 설명)
           pages/   main_menu_model · robots_page_model
           window/  window_focus · key_help · window_model<Page, Dialog, Component> (쌓기 · 창 · Tab 고리 · 키 나누기 · 미뤄 둔 바꾸기)
include/srf_viz/tui/
  component · style · app · window · ui · busy_handle · plugin · plugin_registry (= core::PluginRegistry<tui::Plugin>) · terminal (FTXUI 어댑터)
  bars/    bar · hint_bar
           menu/  menu_bar
           state/ state · text_state · connection_state · robot_state · topic_rate_state · state_bar · top_state_bar
  menus/   menu_item · action_item · go_menu · toggle_item · info_item · menu
  pages/   page · main_menu · robots_page
  dialog/  dialog · confirm_dialog · input_dialog · select_dialog · multi_select_dialog · pager_dialog · busy_dialog · form_dialog
  views/   view · text_view · tail_view · map_view          painter/ tui_map_painter          testing/ tui_driver
  launch/  launch_options · command_line · stderr_redirect · launcher (srf_viz_tui 의 main 이 쓴다)
features/<기능>/feature.cmake · tui/      srf-viz 기본 기능 — 기능마다 core 모델 (include/srf_viz/core/models/<기능>) + TUI 화면
  teleop/tui   teleop_dialog · teleop_plugin
  topics/tui   topics_page · topics_plugin              log/tui     log_page · log_alert_state · log_plugin
  diagnostics/tui diagnostics_page · diagnostic_item · diag_state · diagnostics_plugin
  apps/tui     apps_page · app_item · app_detail_page · apps_plugin
  map/tui      map_page · layer_toggle_item · map_plugin
tests/  core/ (단위 — test_presentation = 창 · 메뉴 · 화면 틀 규칙의 기준) · tui/ (헤드리스 시나리오 — 그리기 · 바꾸기만) · support/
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
  ├─ PagerDialogModel · BusyDialogModel          ├─ PagerDialog · BusyDialog
  └─ (models/teleop) TeleopDialogModel           └─ (features) TeleopDialog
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
 └─ Dialog → Confirm · Input · Select · MultiSelect · Pager · Busy · Form · (기능) TeleopDialog   — 각자 core 모델을 그린다
Page → Menu → MainMenu · (기능 화면)                 Window (→ core::WindowModel) 가 쌓는다
```

### 텔레옵 (Strategy)

`TeleopProfile` (어느 키가 어느 축 · 축 × 속도 = 명령) → `GroundProfile` (바퀴: w/x/a/d · q/e/z/c 원호) · `DroneProfile` (w/x · a/d 요 · u/o 옆 · i/k 위아래).
`TeleopModel` (공통 키 · 속도) · `TeleopSender` (20 Hz · heartbeat · 닫으면 정지) · `TeleopChannel` (대상 로봇들 · 여럿인데 대상 없으면 안 보냄).
`TeleopDialogModel` (창 키 · 보내기 수명 · t = 대상 고르기 · Esc 끝) · `TeleopTargetPicker` (UiPort::choose_many 로 여러 로봇 고르기) 는 core.
화면은 `TeleopDialog` (미터 · 글 그리기) + `TeleopPlugin(profile, key)` — 바퀴 · 드론을 같은 플러그인 클래스로.

## 9. 시험

- core: Store(같은 토픽 한 번 구독 · 로봇별 값) · Task(화면 스레드 전달 · 주인 사라짐) · MapGrid 피라미드 · Viewport 왕복 · 도구.
- TUI: `TuiDriver` 가 Window 에 키를 넣고 화면 글(헤드리스 `ftxui::Screen`)에서 기대 글을 찾는다 — 키를 보낸 **뒤**의 화면만 본다.
- Qt · Web: 기존 시험 그대로 (화면은 옛 것).
- 가짜 로봇: 시험은 엔진 Context 하나에 가짜 토픽 · 서비스를 띄워 붙는다.
