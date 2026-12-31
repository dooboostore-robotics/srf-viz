# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project adheres to
[Semantic Versioning](https://semver.org/spec/v2.0.0.html). No version has been released yet.

## [Unreleased]

### Added

- **Breaking**, web: a page has three WebSockets, `/ws/topic`, `/ws/service` and `/ws/action` (`?page=` ties them together), instead of `/ws`. A large message on one does not hold up a stop on another, and the order in which the page sent is kept. `WebRpc::add_stop`: a stop does not wait for what is still on its way, and what was sent before it and is not done yet is refused or dropped, for `e_stop/press` that of every page (`host.sendString`, `sendBinary`: `{ moves: true }`). `WebRpc::add_query`: what only reads is not refused. `HttpServer` takes the `WebRpc` itself.
- Web: what a plugin gets as `host` comes from classes that get their services injected (`src/web/front/src/plugin/`, `CommandService`); `utils/viewer.js` is gone. **Breaking**: the tab of a plugin that wants the line of tools above it says so with `tools: true` (the MoveIt tab had it by its name).
- Web: a plugin gives a `PluginDefinition` (`export default { name: (host) => … }`): its tab in the middle, its panel on the right, made when they are opened first, with `connected` and `disconnected`. HTML text given for a screen is cleaned of what would run. `srf-viz/device_status`: what one device says of itself in `diagnostics`.
- **Breaking**, web: the names of the elements start with `srf-viz-` (`<srf-touch-pad>` → `<srf-viz-touch-pad>`, …), those of a library with its name.
- Web: HTTPS with `--https FOLDER`, and `--make-certificate FOLDER`, which makes the certificate of this PC once. A phone installs it from `/certificate`; then its browser gives the page the camera, the microphone and the sensors. Needs OpenSSL 3 when it is built. HTTP stays the default.
- Web: `<srf-touch-pad>` (was in iphone-srf), `host.sending()`, and the browser reads `Joy`, `JoyFeedback`, `BatteryState` and `srf_msgs/Audio`. `Writer` takes large payloads (a camera image) and has `f32`. An `Image` published by a browser has `QOS_SENSOR_DATA`: old ones are dropped when the line to the robot is blocked.
- Qt: the tab of a panel can have a shorter name than its title (`dock->setProperty("srfTab", key)`), as the name of a plugin in the web.
- Web: a panel can import what a library named `…-srf` exports (`from 'openarm-srf'`), as from `srf-…`.
- Qt: `picture_of(image)` (`qt/picture.hpp`): the picture in an image message, depth in the colours of the web's `drawDepth`.
- Qt: `VizOptions::builtin_views`, as in the web: a viewer of several Apps has its tabs in the order Apps, 2D map, 3D map. The sides start with the widths of the web, the window can be narrower than its widest tab, and the line above the views scrolls sideways then. The table of Apps has no dot any more, like that of the web.
- Qt: a plugin can put its own switch above the views (`VizHost::add_display_tool(key, label)`) and controls in the line of the point size (`add_3d_control`), as in the web. For what covers the scene: `SceneCanvas`, `PointStyle`, `PointCloudLayer` and `core::draw_points` (points as squares that grow when they are near, as in the web; until now at most 30,000 thin ones). **Breaking**: `PointCloudView` and `qt::draw_points` are gone.
- Qt: the target picker shows the servers this viewer connects to, as in the web: add one (also for the next start, in the file of `--config`), disconnect, connect, remove, "Connect to me", and ask another App to connect here (was in the Apps tab). It opens without any App too, and a click on the row of an App chooses only that one. Web and Qt share `core::AppServers`.
- Qt: one map on the floor for all the Apps (`VizModel::set_floor_map`), boxes of plugins at the bottom right of the 2D and 3D views (`VizHost::add_scene_control`), and in the table of Apps the columns points, plan, local plan, trail and markers as the plugins add them (`AppOverlays::add_column`) and a second line under the name (`set_note`), as in the web. What is not drawn of an App is chosen anew once.
- Qt: "follow (F)" in the tool line of the 2D map too, as in the web: one value for 2D and 3D. Dragging the view ends it, in the web now in 2D as well (the map slid back).
- "Connect to me" in the three viewers, with security on or off and without `--peer-port`: a server the viewer is attached to, an App found on the network or an address is asked to connect to the viewer (`core::ConnectToMe`, was `core::ask_to_connect`). A viewer started without any server can connect later.
- Terminal: `LaunchOptions::context` (threads, remappings and packages of the App, from the `main` of a project), `Window::open_tab(id)`, the keys `shift+left` and `shift+right`.
- Qt: `TipHandle` (`srf_viz/qt/tip_handle.hpp`), the handle at the tip of an arm as in the web. **Breaking**: `SceneView` tells `moveit_target_dragged(transform, turned)` and `moveit_grip_dragged(open)` instead of `moveit_target_dragged(x, y, z)` and `moveit_pitch_dragged(degrees)`.
- For the panels of libraries: `srf-viz/tip_handle` (`TipHandle`: a handle at the tip of an arm to move and turn it and to open the gripper), `srf-viz/scene3d` (`Scene3d`: a 3D canvas of a tab with its eye and floor) and `srf-viz/pose`.
- `srf-viz/util`: `drawDepth(canvas, image)`, the depth picture of the camera tabs (was in realsense-srf).

- Qt: COLLADA meshes (`.dae`) of a URDF, with the colours of their materials, as in the web. They are read beside the screen thread.
- Qt 3D: a view that is higher than wide shows as much as the web does (58° across its shorter side), so nothing is cut off at the sides.
- Qt 3D: the slider "point size" at the bottom right, as in the web (`SceneView::point_scale`).
- Qt, for the tabs of plugins: `SceneView::look_from`, `set_ghosts`, `eye` and `draw_way`, and `RobotModel::moved_links`: where the links would stand with other joint values.

### Changed

- Qt: a panel no longer stays empty when its App became the reference ★ by itself a moment before: `VizModel::focus_robot()` is now always the App that the screen sends to, never one ahead of it.
- Qt and terminal: one rule for the Apps, the targets and the reference ★ (`core::Robots`) and for driving (`core::DriveChannel`, new). An App that became the target only because nobody else was there leaves again when an App chosen the last time connects; before, both were driven. When a person has used the views or panels already (Qt: a press or a key, terminal: any key) it stays, and the one that connects is no target: a robot that was sent somewhere keeps getting the cancel and the stop. Only a robot that was driven from here, or that a person takes out of the targets, gets the stop of a target that leaves. The targets kept for the next start are those a person chose. The terminal lists an App as soon as it is attached, not first when it sent something, and does not drive all of them in the moment before a target is chosen.
- **Breaking**, web: a plugin file is `export default { name: (host, entry) => PluginDefinition }` and nothing else. `export const plugins` and `export function init` are not read any more: such a file is an error on the screen. The events `app-reference`, `app-targets` and `app-offline` of the window are gone (`host.references`, `host.targetChanges`, `host.cleared`), and `element` of `srf-viz/util` (`elementOf(host.window.document)`). A plugin that takes the global `window` or `document` is not built.
- Web: the `Origin` of a request must be the one this server was started with. A viewer over HTTP no longer takes `https://` pages of a proxy in front of it: use `--https`.
- Qt: every chosen App is drawn as the reference is, with its own map, costmaps, scan, paths, trail and robot model (was: a square with a line), and the names lie over the point clouds, as in the web. `AppScope` (`srf_viz/qt/app_scope.hpp`): inside it `VizModel` gives the values and the TF of that App. **Breaking**: `VizModel::app_snapshots` is gone (`drawn_apps` + `AppScope`), `tf_buffer()` is const.
- Qt, as in the web: the colours of the map (the unknown stays the background, no frame around it), the costmaps are off until chosen and let the map show through, the names of the Apps stand one above the other instead of over each other, and only when there is more than one App.
- Qt: the TF axes of every chosen App in 2D and 3D, with a box for each in the table of layers (was: only of the reference). A display switched off in the tool line is off for every App, as in the web.
- The three viewers receive only from the Apps chosen as targets: the others no longer send their topics (`core::Reception`; the web viewer joins what all its browsers chose). Needs peer protocol 20 of srf-engine on every machine. `ContextLink::set_app_muted` and `muted_apps` are `reception().mute` and `muted_apps`; `TopicSpec::from_all` keeps a topic coming from every App.
- Qt: a topic that a plugin subscribes to itself is ticked in the list on the left, with its Hz, and can be switched off, as in the web.
- Qt 3D: the first view is as high as in the web.
- Qt 3D: the parts of a robot are painted side by side, large meshes on a grid of 2 mm: 18 ms instead of 85 ms for the two arms of an OpenArm. A robot that stands still on the screen is painted once.
- **Breaking**: `srf_viz::qt::load_stl` is `RobotMesh::read` (`srf_viz/qt/robot_mesh.hpp`).
- Qt: the viewer looks like the web viewer: the header, the topics of the chosen Apps on the left, the views 2D and 3D with one tool line, the boxed panels on the right, the line of help at the bottom, colours and fonts, and at the bottom left of the views the table that switches TF, scan, model, plan, local plan and trail for each App. The list "Displays" is gone from Qt and from the terminal; what is drawn is switched above the views. The table of fixed frame, TF and connection texts on the left is gone too. **Breaking**: `MapView2D::set_show_*` is `set_enabled(key, on)`, `--tab map` is `--tab 2d`, and a plugin writes its keys with `VizHost::add_hint` instead of the label `keyHelp` and asks for a switch with `VizHost::add_display_tool`.
- Qt 3D: lines and maps that reach behind the eye are cut there instead of not being drawn.
- The topics on the left of the three viewers are those of the Apps chosen in the target picker, one group per App that folds (web and Qt: a click on its name, terminal: `Enter` or `Space`). An App that connects later is asked for its topics at once.
- Web: a request that was given up (no answer in time) is not sent any more when the connection comes back.
- Web: the details of a topic or an App and the parameters are asked in the slow queue. An App on a bad network no longer holds up every other button.
- **Breaking**: the tabs on the right of the terminal viewer have no letter keys, and `m` no longer goes to the overview. `Tab` goes to the tabs, `←` `→` open the next one. In tests: `TuiDriver::open_tab(id)`.
- Qt: a graph too narrow for its names and values leaves some out instead of writing over the title.
- The Qt viewer that comes with srf-viz is `build/qt/srf_viz_qt` (was `srf_viz_app`), like `srf_viz_web` and `srf_viz_tui`. The `main.cpp` of the three stand in the same place: `src/qt`, `src/web`, `src/tui` (was `src/tui/launch`).
- `viz/web/front/` of a library is a `pnpm` project of its own, with its own esbuild and TypeScript: `build.mjs` there makes the one file (`pnpm build`). What stays outside of it is said by the esbuild plugin of srf-viz, `src/web/front/esbuild_plugin.mjs`.
- `--secret-key-file` and `--server-public-key` (were `--key-file`, `--server-key`), and `server_public_key` in `VizOptions`, `VizWebOptions` and `LaunchOptions`. The Qt viewer stops on an option that its help does not list.

### Added

- Web: `host.urdfTransforms(positions?)`, where the links of the robot are now or would be with other joint values.
- Web: COLLADA meshes (`.dae`) of a URDF, with the colours of their materials. Large meshes are read off the page's thread, and their round faces are smooth.
- Web: a robot without `base_link` (an arm on a stand, its root `world`) is drawn from the root of its URDF. Web and Qt: a visual mesh that cannot be read (`.dae`) is drawn by the collision mesh of its link, before the 3 cm box.
- The window of a topic shows a node with its id, `lidar_front#3f2a1c`. A page can send a message to one node, `pak:base`.
- Web panels of a library in TypeScript with SWC: `viz/web/front/*.ts` → one file, `artifacts/viz/web/<library>.js`, that names its plugins. `src/web/front/build.sh --library <folder>` builds it, `srf_viz_web_library(<target>)` in CMake builds it when it changed and tests that the committed file is current ([how](docs/web.md#the-panels-of-a-library-in-typescript)). SWC is served as `/swc.js`, one copy for the page and the plugins. Plain `.js` plugins need no build.
- E-STOP (no torque) and E-PAUSE (stops, keeps its torque) in the window that chooses the apps, in the three viewers, for robots with `hardware/e_stop_trigger` (`0` and `1`; the state is `hardware/e_stop_level`) ([opencr-srf](https://github.com/dooboostore-robotics/opencr-srf#e-stop)): "E-STOP all" and "E-PAUSE all" under the list for every connected robot (terminal: `!`, also while a window is open, and `P`), and a switch for each at the end of each line for that robot only. A filled button is on; a short press always stops, holding it for 1 s (terminal: `r`) resets. The line tells what the robot reports, a silent robot as unknown with its last state, and why a reset was refused (a goal that is still ending, a topic that still commands a motion).
- Web: on a narrow screen (a phone) the middle fills the whole page when both side menus are folded (`?left=0&right=0`).
- Apps panel: the names of the servers an App is attached to, its fallbacks, and where it is now when one took over; the relay filter with servers. `network.relay` of the `--config` file goes before what `--peer-port` turns on.
- `[` and `]` fold the left and right side in the web and Qt viewers, as in the terminal viewer. `Ctrl+[` and `Ctrl+]` still work in Qt.
- The three viewers speak English and Korean. Qt and terminal: `--lang en|ko`, else the system language. Web: `?lang=`, else the browser's language, with an `EN`/`KO` select box at the top right. The page changes it at once, without loading again: `t('key')` and `say(node, text)` from `/i18n.js` put every language on the page and CSS shows one, a plugin hears of it with `host.app.observeMessage('viz:lang-changed')`; `tr` is only for a canvas and `confirm()`. Plugins: `t` from `/i18n.js`, `QObject::tr` in Qt, `srf_viz::i18n::tr` elsewhere, keys in the source and the texts in the repository's `artifacts/lang/`, one file per language ([how](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/translations.md)).

- The language can be changed while the viewer runs: an `EN`/`KO` box at the top right in Qt (remembered on this computer), the `L` key in the terminal. Open tabs, chosen things and typed values stay. Qt plugins write a text with `say(widget, "key")` and `on_language(owner, …)` (`srf_viz/qt/translator.hpp`); terminal plugins give keys (`i18n::tr_later("key")`) to menus, sections, layers and tools.
- Web viewer: a script policy (only the gateway's own `.js` files run), and a test in a real Chrome of what plugins rely on ([docs](docs/web.md)).
- Terminal viewer: a graph of the last minute under the numbers of a topic and of an App link, when the window is tall enough. Drawing parts for the next screens (big numbers, charts, radar, filter list, route map, ...) in `tui/painter` and `tui/views` ([list](docs/tui-expressions.md)).

### Fixed

- Web: one wrong message of a browser (another kind of message on a topic that exists) ended the whole viewer. It is dropped with a line in the log, at most one a second, and an error in one connection ends only that connection.
- Web, HTTPS: a browser that asked twice for new keys (TLS 1.3 KeyUpdate) while a large message to it was blocked lost its connection.
- Web: in the half second before a reference ★ is chosen, a service or an action was asked of any App and a text or joint command went to all of them. Services and actions wait for the reference now, the others are refused with a notice. Of two Apps with one name, the one that was driven is stopped when the name is taken out of the targets. A display that is drawn once can be switched off.
- Qt: on the 2D map a pose or a goal is sent only when the left button that began it goes up. The release of any button sent it, and in the mode "move" of the navigation panel the robot drove off. It is dropped with Esc (the window stays open), when its release never came, and when the view loses the keyboard or is hidden (another tab, the window is gone), the latter in 3D too.
- Qt: "App not connected" breaks its lines in a narrow window instead of being cut off. A view closed by hand stays closed also after a start without its plugin. `--tab` opens a view that was closed (`VizOptions::open_tab`; a tab that an App gives as its default does not).
- Web: E-STOP in the target menu. While a new App came to the list, a press of a finger went to another App and a click on "all" was lost. Ctrl+R with an E-STOP on gave the torque back instead of loading the page again, and so did closing the menu while the button was held. A press that has nowhere to go says so in red.
- Qt, 3D view: a goal looks where it was dragged (its direction was taken from a plane 0.5 m higher), and only the button that began a drag ends it. A window that is left, and Esc during a drag, give the drag up: nothing is sent, and the goal or the target of the arm is where it was (`SceneView::moveit_drag_cancelled`). Enter while the goal or the target of the arm is dragged sends nothing. A drag whose release never came is given up at the next press of the left button. A path is a line without arrows, as in the web.
- Web: when the browser breaks off a press on the 2D map (a call, a gesture of the system), the map tool drops it. It stayed held, and the next press could send a goal to the place of the first.
- The clock of an App on simulated time was written in Korean on English screens. The web page logged "getRootNode is not a function" once for each topic picker when a robot was attached.
- Web: a value that changes while the mouse button is down (a joint value of the Manipulator panel) is clicked. `say()` made its text anew each time, and the press was lost.
- Web, Qt, terminal: the reference App ★ chosen by hand stays when the App remembered from the last time connects later. It took the ★ back, and the next goal or command went to it.
- Qt: a ★ App that does not answer no longer holds up the window. `run_in_background` carries the reference App over to its thread, so what a panel asks there goes to the App the user sees; the topic dialog and the Apps panel use it too. Closing the window wakes the calls that still wait and ends them before the plugins go (was: up to 5 seconds). The chosen Apps are written to the settings when they change, not every second (each write held up the window for 20 – 100 ms).
- Web viewer: `tf` is no longer thinned. When several nodes of an App sent theirs at the same moment only one got through, and the robot could stand at the origin for seconds.
- Web viewer: a display switched on with the button above the view also subscribes to its topics. It stayed empty when they had been switched off in the topic list.
- Web viewer: a browser message above 128 KB (Chrome sends it in pieces) closed the connection; the pieces are joined now, up to 4 MB.
- Terminal viewer: `Tab` also stops at the tabs of the right column; `←` `→` move along them and open each, `Enter` goes in.
- Terminal viewer: a robot, goal or waypoint on the 2D map is a ● at its place with a short, thicker line to the way it faces; the crosshair no longer covers it.
- Terminal viewer: the 2D map is no longer stretched to twice its height, keeps every wall cell at any zoom, never shows unknown as free, and is readable without color.
- Terminal viewer: ● and ○ no longer cover the name of the map layer beside them.
- Terminal viewer: a two-cell letter (Korean) cut by the right edge no longer spills into the next line.

### Changed

- Web viewer: the Displays box at the left is gone. What is drawn is switched in each view, with the buttons above it.
- Web viewer: building it with CMake also builds the page when its sources changed (Node, `pnpm` and the packages checkout needed, else the committed `artifacts/web` is served), and `src/web/front/build.sh --watch` builds at every save. A build that fails leaves it as it was.
- Web viewer, what plugins get: `/plugins/time_chart.js` is gone. A line of `<srf-time-chart>` without a `color` gets the color of its axis.
- Web viewer, what plugins get: `host.urlState` and `/url_state.js` are gone, `host.router` is the router of SWC (`getSearchParams().getAll(name)`, `replaceUpsertSearchParam({ name: [values] })`). Old links still open the same view.
- Web viewer, what plugins get: everything attached is an App, so the names say so. `host.robots` → `apps`, `robotLabel` → `appLabel`, `setFocusRobot` → `setReference`, `setRobotVisible` → `setAppVisible`, `setRobotLinks` → `setAppLinks`, `setViewRobotExtra` → `setViewAppExtra`, `drawingRobot` → `drawingApp`; `focusRobot` is gone (`reference`). `addView({robots})` → `apps`, `addPanel(…, {allRobots})` → `allApps`, `info.robot` in `draw3d` → `info.app`. The old names do not work any more.
- The panels that ship with srf-viz stand in the viewer they belong to: `src/qt/plugins`, `src/web/plugins`, `src/tui/plugins` and `src/web/front/src/plugins` (were `plugins/` and `features/`). A project's terminal viewer includes `srf_viz/tui/plugins/default_tui_plugins.hpp` (was `features/default_tui_plugins.hpp`). The targets `srf_viz::apps` and `srf_viz::diagnostics` are part of `srf_viz::qt_plugins`.
- Web viewer: the page is made in `src/web/front` (`src` in TypeScript, starting at `index.html` and `index.ts`; `assets`) and the viewer serves `artifacts/web`; `www/` and `web/` are gone.  The addresses that plugins import (`/i18n.js`, `/mesh3d.js`, `/plugins/util.js`, …) are the same.
- Saved maps have a panel of their own, **Map** (id `maps`, from srf-map); the Qt default panels are `slam,maps,navigation,resources`.
- Web plugins: `host.toast(text, ms, true)` is green (done, notice); without it a toast stays red (failure).
- Terminal viewer: the left column is in the order of the web viewer: Displays, Topics, Apps.
- Web viewer: zooms in further, 2D to 4000 px/m (was 400) and 3D to 0.15 m from the point looked at (was 0.6 m).
- The App to attach to is `--server HOST[:PORT]` in all three viewers (was `--robot`).
- A choice of several in the address repeats its name (`targets=pak&targets=pa23`) instead of a comma list; older links with several fall back to the defaults. The browser gives the Apps a message is for as `topic\0app\0app`. A command to several targets is published once, with one list of Apps.

### Security

- The web viewer could be made to send any file its user can read: a request target without a leading slash (`GET x/etc/passwd`) or with a double one (`GET //etc/passwd`) left the static folders. Such targets are now refused (400). The gateway listens on all interfaces by default, so update if others can reach yours.

### Fixed

- Diagnostics without an aggregator (Qt, web, terminal): a node that ended normally, or whose diagnostics were switched off, stayed in the list as OK and then as STALE. Its entry now goes away, as in `diagnostics_agg`.
- Qt viewer: closing it could crash (`SIGABRT` / `SIGSEGV`): a message that arrived while the plugins were being deleted was written into them. The subscriptions now end first.
- Web viewer with several Apps: a browser that connected later got only the last `tf_static` message of each App, so a robot that sends more than one (URDF joints and `map → odom`) was drawn at the origin.
- Web viewer: when the news of the viewer itself came before that of the robot, the viewer stayed the reference ★ and the maps were empty. It now gives way to the first other App, unless a person picked it.

### Added

- Qt `SceneView`: `ArmPreview::touch_boxes` draws see-through boxes next to the arm (the objects a MoveIt goal may touch).
- Gaussian splats of a loaded map as a 3D map `Style`: web `www/splats3d.js` (WebGL 2, sorted in a worker), Qt `core/splats.hpp` (CPU, half size while the camera moves). `PointCloudView::set_painter` gets `moving` and returns whether the picture is rough.
- Web gateway: large messages go to the browser in 64 KiB parts with the small topics in between, and `on_demand` topics (`topicPicker` with `listening: false, qos: 'latched'`) only to the browsers that show them. `host.receivingText(topic)` says how much has arrived.
- 3D point clouds as boxes (web and Qt), with the words of RViz's PointCloud2 display: `Style` `Points` · `Boxes`, `Size (m)` (automatic by default). Web: `info.drawPoints({style, boxSize})`, also for a plugin's own canvas (`www/points3d.js`), `pointStyle` in `util.js`, `addSceneControl(element, '3d')`. Qt: `PointCloudView` widget and `SceneView::add_underlay`. `VizWebPluginInfo::options` carries values an app sets to the plugin's JS (`init(host, entry)`, `entry.options`).
- `Style` `Voxels` for 3D point clouds (web and Qt): one cube with a thin rim per cell of a fixed grid that holds at least `Min points` points, `Size` 2 · 5 · 10 · 20 cm (5 cm at first). Same cells as `Boxes`, which finds its size from the points. Web: `drawPoints({style: 'Voxels', boxSize, minPoints})`.
- Web gateway: `WebRpc::add_message` answers one browser with a message of any size (sent in parts), on a thread of its own; `add(…, slow = true)` puts other long calls (map copy) there too, so commands no longer wait behind them.
- The robot is drawn from its URDF meshes in every view (2D, 3D, MoveIt; web and Qt) through the viewer's `packages` table, one mesh per `<visual>`: `host.urdfVisuals()` / `drawParts` in `www/mesh3d.js` and `qt/robot_model.hpp`. A mesh that can't be read is named on the screen; on the web a click on that line tries again. Colours come from the URDF materials, else from the link name.
- Following a robot in 3D follows its height too (web and Qt).
- 3D meshes (`srf_msgs/Mesh`, block by block) for viewer plugins: `www/mesh3d.js` (WebGL) and `core/block_mesh.hpp` (CPU, for Qt). A viewer joins with `get_mesh`: messages that arrive during the call are kept and applied if they are newer. Seen faces are drawn from both sides, filled ones (never seen, alpha 0.5 · 0.4) from the front only.
- Holes left in a loaded 3D map can be closed on the screen, up to a diameter that a person picks (web and Qt): `mesh.fill(diameter)` in `www/mesh3d.js`, `core/hole_fill.hpp`. Saved faces are always drawn as saved: `loadedFilled` · `loaded_filled` and the sizes of filled pieces are gone.
- Live line graphs for plugin tabs: `<srf-time-chart>` and `qt/time_chart.hpp` (calculation: `core/time_chart.hpp`) — several cells on one time axis, 10 · 30 · 60 s, pause, values under the pointer, gaps left open, reduced to the width of the screen without losing peaks. `<srf-attitude>` and `qt/attitude_view.hpp` draw a device's attitude.
- Topic picker for plugin panels: `<srf-topic-picker>` and `qt/topic_picker.hpp` list the topics of one type and remember the choice.
- The map help line at the bottom left shows only on the 2D, 3D and MoveIt views, no longer over plugin tabs.
- Terminal viewer: small figures in every page — progress bars to an eighth of a cell, waves of recent values (topic Hz, latency, fps, speed), a flowing bar while something is awaited, lights per diagnostics entry, a robot moving towards its goal. Plugins put values into `core::Line` (`figure`, `value`, `note`); the page lines up the columns ([docs/tui.md](docs/tui.md#bars-waves-and-other-small-figures)). `DeviceStatus::history(key)` keeps the last 60 numeric values.
- Terminal viewer: ASCII drawing when the terminal is not UTF-8 (`LANG=C`, `TERM=dumb`), `Ctrl+L` redraws everything.
- The web server asks other devices for a 6-digit PIN, random at every start and shown only in the terminal that started it; this PC (`localhost`) is not asked. Nothing but the PIN page is served before login, wrong PINs wait longer and longer, and requests with a foreign `Host` or `Origin` are refused ([docs/web.md](docs/web.md#opening-it-from-another-device)).
- The web viewer reads `sensor_msgs/NavSatFix` topics (kind 22).
- App cards show what the App passes on between others (`중계 모두`, `중계 viz`, `중계 안 함`).
- Topic details show App, node and the node's C++ class as three columns in every viewer. `core::TopicDetail::Endpoint` and the `topic/detail` RPC have `app`, `node` and `node_class` instead of `who`.
- Topic details (web, Qt, terminal): opening a topic lists its publishers and subscribers in every App with node, real QoS and what each subscriber received and dropped (queue full / too late), asked again every 5 s while it is open. The `qos` line of the web and Qt topic window is now `viz qos`: it is only the viewer's own subscription.
- Teleop (web, Qt, terminal) publishes `cmd_vel_teleop` with `QOS_CMD_VEL`: a command older than 0.3 s is not executed.
- Topic lists (web, Qt, terminal): messages dropped (queue and lifespan), age of the last one, missed deadlines and messages received, red when something is late or a deadline does not match.
- Apps panel (web, Qt, terminal): each App's clock against the viewer's (`시계 +1.23 s (±4 ms)`), red with the reason when it is off, `시뮬 시간` for simulated time.
- `diagnostics` panel for the Qt, terminal and web viewers: overall state (`diagnostics_toplevel_state`) and the grouped statuses of `diagnostics_agg`, or `diagnostics` gathered per name (STALE after 15 s) when no aggregator runs; entries open to their values (a node's publishers, subscribers, services, clients, actions and parameters). All of it lived in `plugins/diagnostics/` (`qt/`, `tui/`, `web/`, shared model `srf_viz::DiagnosticsView`, target `srf_viz::diagnostics`). The web plugin forwards `diagnostics_agg` and `diagnostics_toplevel_state` and no longer merges queued `diagnostics` frames (each node sends its own).

### Changed

- Driving moved out to [srf-teleop](https://github.com/dooboostore-robotics/srf-teleop): the `teleop` and `teleop_drone` plugins (web, Qt, terminal), `TeleopModel` and its profiles, sender and channel, and the keys (W/A/S/D, U/O, I/K, Q/Z). `register_web_plugins`, `register_qt_plugins` and `DefaultTuiPlugins` no longer know them, and the stand-alone viewers (`srf_viz_web`, `srf_viz_app`, `srf_viz_tui`) do not drive: a viewer without the plugin has no driving keys and no hint about them. Gone from the web host API: `setTeleopSpeed`, `onTeleopSpeed`, `enableDroneKeys`; new: `addHint(text)`. Gone from Qt: `SceneView::set_teleop_*`, `MapView2D::teleop_key`, `is_move_key`, `is_teleop_shortcut`; the key help label is now named `keyHelp` so that a plugin can add its keys.
- Terminal viewer: only changed cells are written, at most ten times a second plus once per key (it rewrote the whole screen every time). An installed FTXUI is used only if it is exactly 6.1.9.
- `AppsFormat::spark` is `core::spark`: the usual value sits in the middle, unknown values are `·`.
- Tokens are gone: `--secret-key-file FILE` is this viewer's secret key, `--server-public-key KEY` the robot's public key, and `--config APP_YAML` gives both and, in `network.clients`, who may connect to `--peer-port`. The old options are errors. `--security on|off` overrides `network.security`; with neither, `--peer-port` lets anyone in; with a key given or any security field written (`secret_key_file`, `clients`, …) but no `security`, a viewer with `--peer-port` does not start. `VizWebOptions` / `VizOptions` / `LaunchOptions`: `security`, `secret_key`, `server_public_key` (were `token`, `peer_token`). The Apps panels show `authenticated` as 키 확인 / 누구나.
- **`srf_viz_web --bind` defaults to `127.0.0.1`** (was `0.0.0.0`), also `VizWebOptions::bind_address`: add `--bind 0.0.0.0` to open the viewer from a phone or another PC. An address that is not IPv4 is an error (it used to open every interface).
- The web server refuses request targets that do not start with `/` (`GET x/etc/passwd` read files outside the web folders) and gives a request 5 s in all to arrive.
- Apps are shown and tagged as `name#id` everywhere (was `name(id)`), including the tags plugins get from `host.robots()` and `onTopic`. `srf_viz::web::app_filter_from_tag` is gone: use `srf_engine::net::parse_app`.
- An App that receives nothing (a router) is not chosen as target by itself and is left out of "select all".
- The web topic window also opens for topics the viewer cannot receive, with their publishers and subscribers.
- The web server no longer caches `map_ids` (srf-map folded it into `map_list`).
- Renamed the registration functions to match the libraries' (`<lib>::viz::register_web_plugins` …): `srf_viz::web::register_core_web_plugins` → `register_web_plugins`, `srf_viz::qt::register_core_plugins` → `register_qt_plugins`, `srf_viz::tui::register_core_tui_plugins` → `register_tui_plugins`.
- The web viewer core keeps only the canvas, camera, grid, TF buffer and URDF helpers. Its map layers moved to the libraries that own the data, as display plugins: `map` (srf-map), costmaps · plan · goal · waypoints and the goal / 2D Pose / waypoint map tool (srf-nav `navigation`), `tf` (srf-tf: TF axes, robot model), `odometry` (srf-localization: odom, filtered, trail), laser scan (lds03-srf). The default relay list keeps tf, tf_static, robot_description, joint_states, diagnostics, rosout; each plugin relays its own topics. Host API: overlays take `order` / `order3d` / `bounds()`, new `addMapTool`, `sendBinary`, `Writer`, `frameTransform`, `transformPoint`, `yawOf`, `tfFrames`, `draw.*`; the nav calls (`setGoalArmed`, `sendWaypoints`, `cancelNavigation` …) are gone (srf-nav keeps them). The `Map` view is now `2D`.
- The `markers` and `scheduler` web panels (JS, `markers/*` and `scheduler/call` RPCs, the `scheduler/status` topic) moved to srf-map's and srf-scheduler's `viz/web`; `register_web_plugins` no longer knows them and `srf_viz_web` enables `teleop, diagnostics`.
- The viewer executables' `main.cpp` moved from `apps/{qt,web,tui}/` to `src/{qt,web,tui}/`.
- Headers, namespaces and CMake targets renamed under `srf_viz`: Qt `srf_viz/qt/...`, `srf_viz::qt`, targets `srf_viz::qt` and `srf_viz::qt_plugins`; web `srf_viz/web/...`, `srf_viz::web`, target `srf_viz::web`; terminal `srf_viz/tui/...`, `srf_viz::tui`, targets `srf_viz::tui` and `srf_viz::tui_plugins` (were `srf/viz*`, `srf::viz*`). Engine types are `srf_engine::` (ROS-style: repo name = include folder = namespace = CMake target). Wire, topic, service and action names are unchanged.
- One-step build: srf-engine is fetched from GitHub when it is not next to the repo (`SRF_ENGINE_GIT_TAG`, default `main`); README quick start in one command line.

### Added

- Viewers split out of the srf repository as their own repository; they build against srf-engine found next to srf-viz or through `-DSRF_ENGINE_DIR`.
- Qt viewer (`srf::viz`, Qt 6): 3D scene and 2D map views with plugins for teleop and resources.
- Web viewer (`srf::viz_web`, `srf_viz_web`): HTTP/WebSocket gateway to a running robot with browser panels for markers, scheduler, diagnostics, resources (including a web terminal) and teleop.
- Terminal viewer (`srf::viz_tui`, `srf_viz_tui`, FTXUI): topics, teleop, log and resources plugins.
- Hooks for project-specific viewer apps (`SRF_VIZ_WEB_PROJECT_DIR`, `SRF_VIZ_TUI_PROJECT_DIR`).
- Tests for the terminal viewer plugins (`srf_viz_tui_tests`).
- Web viewer plugins are C++ classes like the Qt and terminal ones: `IVizWebPlugin` / `VizWebPlugin` with `configure(VizWebHost&)` (`add_topic`, `rpc`, `add_www`, `context`), a factory registry (`VizWebPluginRegistry::add(id, factory)`; `add(name, title, module)` stays as the JS-only helper), and static files served from several folders (app overlay → plugin folders → core www). Tests: `srf_viz_web_tests`.

### Removed

- Navigation and arm types are no longer known to the viewers. The Qt `slam` and `navigation` panels, the web `slam`, `navigation` and `mapeditor` panels (with their JS modules) and the gateway's `nav/*` and `map/*` RPCs moved to [srf-nav](https://github.com/dooboostore-robotics/srf-nav)'s viewer plugins (`srf::nav_viz_qt`, `srf::nav_viz_web`; same ids, RPC names and parameters); the Qt `manipulator` panel moved to [srf-manipulation](https://github.com/dooboostore-robotics/srf-manipulation) (`srf::manipulation_viz_qt`). `VizModel` lost its nav2 action helpers (`navigate_to_pose`, `compute_path_to_pose`, `navigate_through_poses`, `compute_path_through_poses`, `cancel_navigation`); the navigation plugin owns those clients now.
