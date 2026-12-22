# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project adheres to
[Semantic Versioning](https://semver.org/spec/v2.0.0.html). No version has been released yet.

## [Unreleased]

### Security

- The web viewer could be made to send any file its user can read: a request target without a leading slash (`GET x/etc/passwd`) or with a double one (`GET //etc/passwd`) left the static folders. Such targets are now refused (400). The gateway listens on all interfaces by default, so update if others can reach yours.

### Added

- `diagnostics` panel for the Qt, terminal and web viewers: overall state (`diagnostics_toplevel_state`) and the grouped statuses of `diagnostics_agg`, or `diagnostics` gathered per name (STALE after 15 s) when no aggregator runs; entries open to their values (a node's publishers, subscribers, services, clients, actions and parameters). All of it lives in `plugins/diagnostics/` (`qt/`, `tui/`, `web/`, shared model `srf_viz::DiagnosticsView`, target `srf_viz::diagnostics`). The web plugin forwards `diagnostics_agg` and `diagnostics_toplevel_state` and no longer merges queued `diagnostics` frames (each node sends its own).

### Changed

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
