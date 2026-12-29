English · [한국어](qt-plugins_KO.md)

# Qt viewer plugins

Core Viz panels are not hardcoded into `VizWindow`. You pick and attach only the plugins you need.

Implemented in srf-viz (`srf_viz::qt::register_qt_plugins(registry, {...})` takes these ids; `srf_viz_qt` enables `diagnostics,apps` by default, `--plugins` changes that):

- `diagnostics` — overall state and statuses (`src/qt/plugins/diagnostics/`)
- `apps` — the Apps dashboard: one card per App that publishes `srf/apps`, with its topics and services (`src/qt/plugins/apps/`)
- `resources` — machine status (CPU per core, RAM, swap, GPU, temperatures): moved to [srf-system-agent](https://github.com/dooboostore-robotics/srf-system-agent)'s `viz/qt` (`srf_system_agent::viz::register_qt_plugins`, target `srf_system_agent::viz_qt`).
- `teleop` — direction pad, speed and W/A/S/D · U/O · I/K keys: moved to [srf-teleop](https://github.com/dooboostore-robotics/srf-teleop)'s `viz/qt` (`srf_teleop::viz::register_qt_plugins`, target `srf_teleop::viz_qt`).

Panels that need a library's types live with that library and are added through the same registry: `maps` (Map: load/save/delete/unload/copy) from [srf-map](https://github.com/dooboostore-robotics/srf-map#viewer-plugin) (`srf_map::viz::register_qt_plugins`), `slam` (SLAM start/stop, the setup in use) and `navigation` (Initialpose Estimate, goals, preview/go/cancel) come from [srf-nav](https://github.com/dooboostore-robotics/srf-nav#viewer-plugins) (`srf_nav::viz::register_qt_plugins`), `moveit` (MoveIt tab: drag the TCP target, plan, preview, execute) and `manipulator` (joint sliders, gripper, Torque/poses of the robot/stop arm/Reset) from [srf-manipulation](https://github.com/dooboostore-robotics/srf-manipulation#viewer-plugins) (`srf_manipulation::viz::register_qt_plugins`). Project-specific panels (arm motion planning, learned controllers, etc.) are added by the project the same way.

Usage:

```cpp
#include <QApplication>

#include "srf_engine/app.hpp"
#include "srf_teleop_qt_plugins.hpp"
#include "srf_viz/qt/plugins/registry.hpp"
#include "srf_viz/qt/viz.hpp"
#include "srf_viz/qt/viz_cli.hpp"

int main(int argc, char** argv) {
  QApplication application(argc, argv);

  srf_viz::qt::VizCliDefaults defaults;   // fixed frame, first tab, default plugin list
  defaults.plugins = "diagnostics,apps,teleop,my_plugin";
  srf_viz::qt::VizOptions options;
  bool help = false;
  std::string error;
  if (!srf_viz::qt::parse_viz_options(argc, argv, defaults, options, help, error)) return 1;
  if (help) return 0;

  srf_viz::qt::VizPluginRegistry registry;
  srf_viz::qt::register_qt_plugins(registry, {"diagnostics", "apps"});
  srf_teleop::viz::register_qt_plugins(registry, {"teleop"});   // srf-teleop (link srf_teleop::viz_qt)
  registry.add("my_plugin", [] { return std::make_unique<MyPlugin>(); });   // your srf_viz::qt::VizPlugin

  srf_engine::App app(nullptr, srf_viz::qt::peer_network_options(options));
  srf_viz::qt::Viz viz(app.context(), std::move(options), std::move(registry));
  if (!viz.initialize(error)) return 1;
  return viz.run();
}
```

`VizWindow` builds **only the base UI**: the header, the topics of the chosen Apps on the left, the 2D and 3D views with their tool line and the panels on the right, all placed and coloured as in the web viewer.
SLAM/map, goals, teleop and arm panels are all plugins. A plugin that adds keys says so itself with `host.add_hint(text)` (the line at the bottom of the views), and asks for the switches it needs above the views with `host.add_display_tool(key)`: `model` · `collision` · `axes` · `joint_axes` · `scan` · `global_costmap` · `local_costmap`. A box of its own at the bottom right of both views goes in with `host.add_scene_control(make)`, and what it draws of every App gets a column in the table of Apps with `host.app_overlays()->add_column(AppOverlays::kMarkers)`: draw it for each of `model().drawn_apps()` whose `draws(app, layer)` is true, inside an `AppScope(app)`.
`Viz` owns the Context, window, plugin loading, timers, screenshots and shutdown;
`main.cpp` only passes external parameters through `VizOptions`.

## Robot model

`host.model().robot_model()` (`qt/robot_model.hpp`) is the robot as every Qt view draws it: `visuals(lookup)` · `collisions(lookup)` give the parts of the links for which `lookup(link)` returns a transform, with their triangles and colour (the URDF material, else a colour by link name). `posed_links(chain)` moves the arm links to another pose, `draw_from_above` paints the parts on a 2D view and `draw_note` writes the meshes that can't be read in one line at the bottom. Call it on the screen thread only.

## Point clouds in 3D

`srf_viz::qt::PointCloudView` (`qt/point_cloud_view.hpp`) is a stand-alone widget with its own orbit camera for plugin tabs. `set_layer(i, points)` takes the points (`core::decode_points` reads a `PointCloud2`), `style_controls("settings_key")` gives the `Style` (`Points` · `Boxes` · `Voxels`) and `Size (m)` controls, remembered in `QSettings`. Boxes fill the cells of the cloud and join without gaps; size 0 finds the cell by itself. Voxels are the same cells at a chosen size (2 · 5 · 10 · 20 cm, 5 cm at first) with a thin rim around each, only those with at least `Min points` points. `set_painter` adds a plugin's own style to the same picture (`Mesh` of the 3D map); `draw_solid_in` draws the same boxes or faces in the main scene through `SceneView::add_underlay` (above the floor map, below paths and robots). Drawing is on the CPU (`core/point_boxes.hpp`), like the rest of the Qt 3D view.

`srf_viz::core::BlockMesh` (`core/block_mesh.hpp`) keeps an `srf_msgs/Mesh` (`apply(message)`, `false` = a message was lost; join with `wait_whole()` after subscribing, then `apply_whole(answer of get_mesh)`) and paints it on the CPU: call `mesh.draw(screen, canvas, {live, loaded})` from `PointCloudView::set_painter`. The painter gets `moving` (the camera is being dragged) and returns `true` when it drew a rough picture for speed: it is called again once the camera stops. `core::decode_splats(cloud)` (`core/splats.hpp`) reads the gaussian splats of `map_splats_loaded`, drawn the same way with `splats->draw(screen, canvas, step)` (`step` 2 = half size, while moving); 500 000 splats take 0.1 – 0.3 s a frame on 4 cores. `core::fill_holes(vertices, triangles, diameter)` (`core/hole_fill.hpp`) closes the holes that are left in `mesh.gather()`, with the same result as the web's `src/web/front/src/draw/hole_fill.ts`; it takes a second or so per million triangles, so call it on a worker thread.

`srf_viz::qt::FillBox` (`qt/fill_box.hpp`) is the field for hole filling (none · small with a diameter · all, or none · diameter with `FillChoice::full = false`): `render(core::FillChoice)` shows it, the callback gets what a person picked. The rules are in `core/fill_choice.hpp`, the terminal uses `tui/fill_ask.hpp`.

`srf_viz::qt::TimeChartView` (`qt/time_chart.hpp`) draws live lines, several cells on one time axis: make a `std::shared_ptr<core::TimeChart>`, `add_cell({...})`, let the subscription callbacks `push(cell, stamp, values, TimeChartView::now())` from any thread, put `view->controls()` (10 · 30 · 60 s, pause) into the tab's toolbar and say with `set_notice(text)` why there is nothing. `srf_viz::qt::AttitudeView` (`qt/attitude_view.hpp`) draws a box with its x · y · z axes: `set(quaternion)`.

`srf_viz::qt::TopicPicker` (`qt/topic_picker.hpp`) is one row that chooses a topic (RViz's Topic field): `new TopicPicker(host.model(), {"imu", "sensor_msgs/Imu", "imu/data", "iphone.imu"}, panel)` — label, type, default topic, `QSettings` key. Subscribe to `topic()` and again on `changed(topic)`; `available()` tells whether the reference robot publishes it now.
