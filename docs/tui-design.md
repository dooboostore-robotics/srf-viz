English · [한국어](tui-design_KO.md)

# srf-viz terminal viewer design (tui-design)

How the three viewers are split today: [architecture.md](architecture.md). How to use this one: [tui.md](tui.md).

This is the design that rebuilt the **TUI (terminal)** of srf-viz on the structure of an older CLI (Lv2_bee_Assignment tools/cli). Any C++ screen can use core (models and presentation models that know no screen), but
**Qt and Web keep their existing screens (the old Qt window · src/web/front)**, and Qt gains features with the web viewer as the reference (decided 2026-12-21). The terminal viewer has the same three columns as the web viewer (lists on the left, view tabs in the middle, plugin tabs on the right). Where Qt or Web appears below, it means "it can use the same core".
The three screens have the same class names with the same responsibilities, and follow the same key and flow conventions. Only the drawing differs.

Modelled on: the Component · Window · Bar · State · Dialog · View · Page · Menu · StateStore · Bus structure of an operator CLI (visualkhh/Lv2_bee_Assignment `lv2_module6/tools/cli`).

---

## 1. Principles

1. **One class, one responsibility.** Keeping state (Store), topics (TopicService), service calls (ServiceService), actions (ActionService), the screen frame (Window), parts (Component), dialogs (Dialog) and pages (Page) are never mixed.
2. **The screen is the result of drawing the state.** A part reads the state (Store · Model) and draws it. A key only changes the state; it never edits the screen directly.
3. **Everything between the screen and a robot goes through the three services.** A plugin does not make a node to subscribe on its own, and does not call a service on the screen thread.
4. **Never block.** A service call or a goal is sent on a worker thread and the result (Task) comes back on the screen thread. A key press shows "in progress" at once.
5. **Write the same thing once.** Map math (MapGrid · Viewport · tools · overlay math) and feature models (Model) live in core, which knows no framework; only the drawing is separate per screen (Bridge).
6. **Keep the screen thin.** Logic such as key rules, dialog state and menu movement lives in the core presentation models (core/presentation); the TUI only draws and passes keys on.
7. **A plugin knows only App.** In `install(App&)` a plugin adds menu lines, state cells, routes, map overlays and tools. It does not touch the inside of Window.

## 2. Layers

```text
┌──────────────────────────────────────────────────────────────────────────┐
│ Apps (examples/*/viz/{tui,qt,web})   main: make the App + pick plugins   │
├──────────────────────────────────────────────────────────────────────────┤
│ Plugins (viz/ of each library)  Plugin::install(App&)                    │
│   Page · State · Layer · Tool                                            │
├──────────────────────────────────────────────────────────────────────────┤
│ Framework (per screen)  srf_viz::tui · srf_viz::qt · web page            │
│   App · Ui · Window · Component · Bar/MenuBar/StateBar/State · HintBar   │
│   Dialog/InputDialog/ConfirmDialog/PagerDialog/BusyDialog/FormDialog/... │
│   Page/Menu · MenuItem/ActionItem/GoMenu/ToggleItem/InfoItem             │
│   View/MapView/TextView/TailView · the MapPainter implementation         │
├──────────────────────────────────────────────────────────────────────────┤
│ core (C++, knows no framework)  srf_viz::core                            │
│   Signal · Dispatcher · Lifetime · Task · Worker                         │
│   TopicService · ServiceService · ActionService · Goal                   │
│   Store · TopicSlot · Rate · Robots · Navigator · Params · Key           │
│   map: MapGrid · Viewport · Layer · MapPainter · MapTool · MapScene      │
│   models: DiagnosticsModel · AppsModel · TopicsModel · LogModel …        │
├──────────────────────────────────────────────────────────────────────────┤
│ srf-engine (Context · Node · topic · service)                            │
└──────────────────────────────────────────────────────────────────────────┘
```

Web uses the existing web page (`src/web/front`) and gateway (C++ `srf_viz::web`) as they are.

## 3. Shared classes (core)

| Class | Responsibility | Pattern |
|---|---|---|
| `App` | Composition root. Makes and connects Store · the three services · Robots · Navigator · Ui · Window · plugins. The only entry given to a plugin | Composition Root · Facade · Mediator |
| `Store` | Keeps the latest subscribed values. Subscribes to a topic only once and hands out `TopicSlot<T>`. Kept separately per robot (origin) | Repository · Flyweight · Observer |
| `TopicSlot<T>` | The latest value of one topic (per robot) · receive rate (`Rate`) · version · `changed` signal | Observer |
| `Robots` | The connected robots (Apps) · the target (focus) · App id → "name#id" (app_label) | Observer |
| `TopicService` | Topics: `subscribe` (the `TopicSlot` of the Store) · `publish` (to the reference ★, or `app`) · `publish_to_targets`. Driving is `DriveChannel` | Gateway |
| `ServiceService` | `call_service` · `call_service_to_targets`: the answer is a `Task`; `read` makes the value of the screen from it, or throws why it was refused | Command · Gateway |
| `ActionService` | `send_goal` (a `Task<Goal>`: was it accepted) · `cancel_goal` · `cancel_goal_to_targets` · `start_by` (moves the robot by a service) · `stop_by` (stops by another path). A cancel does not wait for the calls before it, and what moves the robot and is not sent yet is dropped | Command · Gateway |
| `Goal` | A goal that was sent: `accepted` · `result` (a `Task` of its own) · `cancel`. Its feedback comes to the screen thread | Proxy |
| `Task<T>` | The result of one job on a worker thread. The `then` callback runs on the screen thread, and is not called when its owner is gone | Future/Promise |
| `Navigator` | Opens a page by name: `navigate("map", {mode: "goal"})`. Plugins register the routes | Registry · Factory Method |
| `Ui` | The entry for opening dialogs: `confirm` · `input` · `form` · `select` · `pager` · `busy` · `toast` | Facade |
| `Window` | The screen frame: title line · TopStateBar · left (`SidePanel`: topics · Apps · overlays) · centre (view tabs: the map + `main_view()` of the Pages) · right (plugin tabs · menu and status of the Page) · HintBar. Page stack (back · main), dialog stack (modal), focus ring (Tab), key dispatch | Composite · Chain of Responsibility · Mediator |
| `Component` | The top parent of every screen part: `focusable` · `hints()` · `on_key(Key)` · `activate()` · drawing | Composite |
| `Bar` → `MenuBar` · `StateBar` · `HintBar` | A bar | Template Method |
| `State` | One cell of the state bar: `text()` · `tone()` (empty text = hidden). Enter on a focusable cell calls `navigate` | Template Method |
| `Dialog` → `InputDialog` · `ConfirmDialog` · `SelectDialog` · `MultiSelectDialog` · `PagerDialog` · `BusyDialog` · `FormDialog` | A modal dialog. The base does the frame, size, key loop and handing over the result; a subclass only does `content()` · `on_key()` · `on_tick()` | Template Method |
| `Page` → `Menu` | One page. `title()` · `menu()` (menu on the right) · `status()` (status below it) · `main_view()` (the big view in the centre, the map when there is none) · `on_enter/on_leave` | Template Method |
| `MenuItem` → `ActionItem` · `GoMenu` · `ToggleItem` · `InfoItem` | One menu line: `key` · `label()` · `visible()` · `enabled()` · `activate()` | Command |
| `View` → `MapView` · `TextView` · `TailView` | A big part that can take the focus | Composite |
| `MapView` | Draws the core `MapScene` (MapGrid · Viewport · Layers · the current MapTool) with the `MapPainter` of the screen | Bridge · Strategy (tools) |
| `Plugin` | `info()` · `install(App&)` · `uninstall()` | Plugin · Abstract Factory(Registry) |

### 3.1 Map (core/map) — the three screens use the same math

| Class | Responsibility |
|---|---|
| `MapGrid` | OccupancyGrid → cell kinds (UNKNOWN < FREE < OCC) · a **walls-first pyramid** (merges 2×2 with max → thin walls survive when zoomed far out) |
| `Viewport` | Centre · scale (`scale` = metres per screen unit) · the pyramid level for that scale `level()` · fit · to_screen / to_world · pan · zoom |
| `Layer` (abstract) → `GridLayer` · `CostmapLayer` · `PathLayer` · `ScanLayer` · `FrameLayer` · `PoseListLayer` · `PolygonLayer` | One overlay. `draw(MapPainter&)` — knows no screen |
| `MapPainter` (abstract) | `grid` · `costmap` · `line` · `polyline` · `polygon` · `dot` · `arrow` · `text` · `crosshair`. The only implementation today is `TuiMapPainter` of the TUI (quarter blocks + braille) |
| `MapTool` (abstract) → `ViewTool` (default) · `PoseTool` · `WaypointTool` · `PointTool` · `PolygonTool` · `BrushTool` | What keys and the pointer do on the map now (State/Strategy). Results come through callbacks (`on_pose(x, y, yaw)` …) |
| `MapScene` | All of the above together (Composite of Layer) · following the robot · crosshair |

One map page serves many uses **through tools and callbacks** (view · goal · initialpose · waypoints · markers · zones · map editing). There is no new page per use.

## 4. Keys (TUI — enforced by WindowModel)

| Where | Keys |
|---|---|
| Anywhere | `Tab` / `Shift+Tab` focus ring (left → centre → right → its tabs → state bar; on the tabs `←` `→` open the next one, `Enter` goes in) · `b` back · `[` / `]` fold the left / right column · `<` / `>` change the centre view · `Ctrl+W` / `Ctrl+T` close / reopen a view · `r` follow the robot · `t` pick the target · `Ctrl+L` redraw everything · `?` help · `q` quit |
| Left | `↑↓` move · `Enter` open (on a group header: fold and unfold) · `Esc` to the right |
| Right (menu) | `↑↓` move · `Enter` run · item key (number · letter) · `Space` fold a panel · `Esc` / `←` / `b` back |
| Centre part | The part gets the key first (e.g. map: ↑↓←→ pan · +/- zoom · f fit · numbers toggle overlays · Enter mark). Of the keys it does not take, Esc goes to the right |
| State bar | `←→` cell · `Enter` open · `Esc` to the right |
| Confirm dialog | `y` yes · `n` / `Esc` no · `Enter` the default |
| Input dialog · form | `Enter` OK (if validation fails, the reason shows in the dialog) · `Esc` cancel · in a form `Tab`/`↑↓` change the field. **Global keys do not work while typing** |
| Result dialog | `↑↓` `PgUp` `PgDn` scroll · `Enter` / `Esc` close |

Key names are one core `Key` (`"up"` `"enter"` `"esc"` `"tab"` `"a"` …).

## 5. Flow conventions

- **Move between pages only through the Page stack of Window.** `window.push(page)` · `back()` · `home()`. GoMenu pushes, Esc goes back.
- **What the user must know before deciding goes in the body of the confirm dialog.** `ui.confirm({title, body, default_yes}, cb)`.
- **Check values in the validate of InputDialog/FormDialog.** If it returns a reason, the dialog stays open and shows it.
- **Cancel does nothing** (and prints nothing).
- **Show work in progress.** A command that waits, such as `call_service(...)`, goes with `ui.busy(label)` — even if it takes seconds, the user knows the key was taken. The result or failure goes to `ui.toast` or a result dialog.
- **If the result is several lines, use a result dialog (pager).**
- The state bar keeps updating while a dialog is open.

## 6. Threads

- Engine callback threads: put the value in `TopicSlot` and raise the version. `changed` goes to the screen thread through `Dispatcher` only once (coalesced).
- Worker threads (`Worker`, owned by App; `ActionService` has its own for cancels): blocking work such as service calls. A goal holds one only until it is accepted; `GoalWatch` asks for its end. Results go to the screen thread through `Dispatcher`. **There are no detached threads** — their owner waits for them to finish when it goes away.
- Screen thread: every Component · Dialog · Page · and the screen-side state of the Models. With a `Lifetime` token, no result is sent to an owner that is gone.
- `QueueDispatcher` is the only `Dispatcher`: in the TUI `App::tick()` calls `drain()` each time the screen is drawn (every 0.1 s · once per key), and a test calls `drain()` itself. Qt does not use `Dispatcher`: `qt/background.hpp` returns results with `QMetaObject::invokeMethod(…, Qt::QueuedConnection)`.

## 7. Plugins

```cpp
#include "core/navigation_model.hpp"  // viz/ of srf-nav (srf_nav::viz_core · srf_nav::viz_tui)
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
    model_ = std::make_unique<NavigationModel>(app.topics(), app.actions());             // core model (knows no screen)
    app.navigator().route("navigation", [&app, this](const core::Params&) { return std::make_unique<NavigationPage>(app, *model_); });
    app.window().main_menu().add<tui::GoMenu>("n", i18n::tr_later("my_repo.nav.navigation"), app.window(), [&app] { return app.navigator().make("navigation"); });
    app.window().state_bar().add<tui::TextState>(1, [this] { return model_->goal_text(); });  // state cell
    app.map().add_layer<core::PathLayer>("plan", i18n::tr_later("my_repo.nav.plan"), app.topics().subscribe<srf_engine::msgs::Path>("plan"), app.frames(), core::palette::kPlan);  // map overlay
  }

 private:
  std::unique_ptr<NavigationModel> model_;
};
```

One plugin set = **one core model** (`<lib>/viz/core/`) + a Page/State/Layer per screen (`viz/{tui,qt,web}/`).
The model holds the subscriptions, commands and math; the screen side holds only drawing and keys (MVVM).

## 8. Folder and file rules

**One class = one file** (the same rule as `dialog/<name>_dialog.py` · `bars/state/<name>_state.py` in the old CLI).
Small value structs used only by that class (Spec · Options · Item · Event) stay in its file.
The only exception is an **umbrella header** that includes several headers at once, such as `layers.hpp` · `tools.hpp` (it defines no class).

> Scope: what was rewritten with this object model (Component · Window · Dialog · Page …) is the **TUI**. Qt and Web keep the look of the old screens (the old Qt window · src/web/front).
> Rules that do not depend on the look (dialog keys · menu movement · key dispatch of the frame · plugin registry) are in `core/presentation`, ready for another screen that needs the same rules.

```text
include/srf_viz/core/
  dispatcher · queue_dispatcher · connection · signal · lifetime · worker · result · task · promise
  key · params · rate · robots · slot_base · topic_slot · topic_inbox · store · bus · navigator · frames · static_transforms · tone · ui_spec · trail · app_label
  point_boxes · block_mesh · splats · hole_fill · fill_choice · time_chart      3D and chart math (used by Qt and the Qt panel of srf-map)
  map/     geometry · pyramid · grid_frame · map_grid · cost_grid · center_snap · viewport · layer · map_painter · map_tool · map_scene
           layers/ grid_layer · costmap_layer · path_layer · scan_layer · frame_layer · pose_list_layer · polygon_layer
           tools/  tool_support · view_tool · pose_tool · waypoint_tool · point_tool · polygon_tool · brush_tool
  models/  diagnostics/ diagnostics_source · raw_diagnostics · aggregated_diagnostics · app_diagnostics · diagnostics_row · diagnostics_model · device_status
           apps/        app_card · app_clock · app_detail · apps_format · link_history · apps_model
           topics/      topic_catalog · topic_probe · topic_choice · topic_detail · stats_text · pretty_json · topics_model
           log/         log_entry · log_buffer · log_filter · log_model (takes all of rosout through TopicInbox)
           map/         map_layer_set
  presentation/                         Presentation Models that know no screen — a screen only draws them
           line (Line · Lines) · figure (Progress · Flow · Wave · Lights · Journey) · ui_port (UiPort: the contract for opening dialogs, implemented by the screen Ui) · plugin_info · plugin_registry<Plugin>
           dialogs/ dialog_model · line_editing (editing one UTF-8 line) · confirm_dialog_model · input_dialog_model · select_dialog_model
                    multi_select_dialog_model · pager_dialog_model · busy_dialog_model · form_dialog_model
           menus/   menu_cursor (↑↓ · multi-digit numbers · item keys) · menu_entry (a menu line described by a model) · section_cursor · fold_state (folding)
           pages/   main_menu_model
           window/  window_focus · pane_layout (widths of the three columns) · key_help · page_stack<Page> (pages of the right side) · view_tabs<Page> (tabs in the middle, and the closed ones) · dialog_stack<Dialog> · next_in · window_model<Page, Dialog, Component> (holds these: Tab ring · key dispatch · deferred changes)
include/srf_viz/tui/
  component · style · app · window · ui · busy_handle · background · fill_ask · plugin · plugin_registry (= core::PluginRegistry<tui::Plugin>)
  terminal (FTXUI adapter) · frame_patch (writes only changed cells)
  bars/    bar · hint_bar
           menu/  menu_bar
           state/ state · text_state · connection_state · app_state · topic_rate_state · state_bar · top_state_bar
  menus/   menu_item · action_item · go_menu · toggle_item · info_item · menu
  pages/   page · main_menu          panels/  side_panel (left column) · section (a group in it)
  dialog/  dialog · confirm_dialog · input_dialog · select_dialog · multi_select_dialog · pager_dialog · busy_dialog · form_dialog
  views/   view · text_view · tail_view · map_view · figure_view          painter/ tui_map_painter          testing/ tui_driver
  launch/  launch_options · command_line · stderr_redirect · launcher (used by the main of srf_viz_tui)
src/tui/plugins/<name>/      built-in plugins of srf-viz — each is a core model (include/srf_viz/core/models/<feature>) + TUI pages
  topics   topics_page · topics_section · topics_plugin              log     log_page · log_alert_state · log_plugin
  diagnostics diagnostics_page · diagnostic_item · diag_state · diagnostics_plugin
  apps     apps_page · apps_section · app_item · app_detail_page · apps_plugin
  map      map_page · map_plugin
tests/  core/ (unit — test_presentation = the reference for dialog · menu · frame rules) · tui/ (headless scenarios — drawing and input mapping only) · qt/ · test_web.cpp · test_*.mjs (the JS of the web viewer, node) · support/
```

### Presentation layer (Presentation Model ↔ TUI View)

The rules are in one place, the core model. A TUI class only draws that model and turns FTXUI input into `core::Key` (MVVM).

```text
core/presentation (rules · state)                 tui (drawing · input mapping)
 DialogModel  on_key → Continue/Close           Dialog  (Template Method: frame · title · footer hint → content() of the subclass)
  ├─ ConfirmDialogModel                          ├─ ConfirmDialog       each View holds its model as a member
  ├─ InputDialogModel ─┐ line_editing            ├─ InputDialog         content(width) is all it writes
  ├─ FormDialogModel ──┘                         ├─ FormDialog
  ├─ SelectDialogModel · MultiSelectDialogModel  ├─ SelectDialog · MultiSelectDialog
  └─ PagerDialogModel · BusyDialogModel          └─ PagerDialog · BusyDialog
 MenuCursor                                      MenuBar     (passes the visible item keys, draws the picked line)
 MenuEntry  ← MainMenuModel                      Page::add_entries → ActionItem · InfoItem
 MainMenuModel  center_lines                     MainMenu (Menu)
 WindowModel<Page, Dialog, Component>            Window      (layout · title line · draws the top dialog over the page)
 key_help                                        (WindowModel opens the help PagerDialog through Frontend.pager)
 UiPort  ←  when a core model opens a dialog               Ui : UiPort (confirm · input · … · busy · run)
 PluginRegistry<Plugin> · PluginInfo             tui::PluginRegistry · tui::PluginInfo (aliases)
```

### Component hierarchy (op/component.py in the old CLI)

```text
Component  focusable · hints · on_key · activate · render
 ├─ MenuItem → ActionItem · GoMenu · ToggleItem · InfoItem      activate() = run (Command) · render() = its line
 ├─ State → TextState · ConnectionState · RobotState · TopicRateState   activate() = open the cell · render() = its cell
 ├─ Bar → MenuBar · StateBar → TopStateBar · HintBar            only lays out its children (Composite)
 ├─ View → TextView · TailView · MapView
 └─ Dialog → Confirm · Input · Select · MultiSelect · Pager · Busy · Form · (library) teleop dialog …   — each draws its core model
Page → Menu → MainMenu · (feature pages)                 Window (→ core::WindowModel) stacks them
```

Teleop (keys → velocity model · dialog · plugin) is in `viz/` of [srf-teleop](https://github.com/dooboostore-robotics/srf-teleop).

## 9. Tests

- core: Store (one subscription per topic · values per robot) · Task (delivery on the screen thread · owner gone) · MapGrid pyramid · Viewport round trip · tools.
- TUI: `TuiDriver` sends keys to the Window and looks for the expected text on the screen (headless `ftxui::Screen`) — it only looks at the screen **after** the key.
- Qt: `tests/qt/test_qt.cpp`. Web: `tests/test_web.cpp` (gateway) and `tests/test_*.mjs` (JS math, when node is there).
- Fake robot: a test starts fake topics and services in one engine Context and connects to it.
