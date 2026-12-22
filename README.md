English · [한국어](README_KO.md)

# srf-viz — SRF viewers

Three viewers for [SRF](https://github.com/dooboostore-robotics/srf#readme) robots: a **Qt** desktop viewer (3D and 2D map), a **terminal** viewer that works over SSH, and a **web** viewer served on `:8080` to any browser. All three attach to a robot (or the simulator) over srf's [PeerNetwork](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/peer-network.md) and draw only what the robot publishes — TF, URDF, maps, costmaps, scans, paths, logs — and every panel or tab is a plugin.

![Simulator (left, ground truth) and Qt viewer (right, topics published by the robot)](docs/images/vnc.png)

## Getting started

Copy the blocks in order. Each one was run as written on macOS and on clean Ubuntu 24.04 and 26.04 machines.

### 1. Prerequisites

CMake 3.25 or newer, a C++20 compiler, git, zlib and zstd (for srf-engine). The web and terminal viewers need nothing else; the Qt viewer needs Qt 6.4 or newer and is skipped without it.

**macOS** — the Xcode Command Line Tools (compiler, git, zlib) and [Homebrew](https://brew.sh):

```bash
xcode-select --install
brew install cmake zstd
brew install qt        # optional: the Qt viewer
```

**Ubuntu 24.04 / 26.04**:

```bash
sudo apt update && sudo apt install -y build-essential cmake git zlib1g-dev libzstd-dev
sudo apt install -y qt6-base-dev        # optional: the Qt viewer
```

Tested with Apple Clang 21 (Xcode 27) + CMake 3.28 on macOS, GCC 13 + CMake 3.28 (Ubuntu 24.04) and GCC 15 + CMake 4.2 (Ubuntu 26.04); Qt 6.9 (Homebrew), 6.4 (Ubuntu 24.04) and 6.10 (Ubuntu 26.04).

### 2. Get the source

```bash
git clone https://github.com/dooboostore-robotics/srf-viz.git && cd srf-viz
```

### 3. Configure

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

srf-viz needs [srf-engine](https://github.com/dooboostore-robotics/srf-engine): a checkout next to this repo (`../srf-engine`, or `-DSRF_ENGINE_DIR=/path`) is used, otherwise the first configure downloads it from GitHub (`-DSRF_ENGINE_GIT_TAG=main`). [srf-tf](https://github.com/dooboostore-robotics/srf-tf) (TF buffer and broadcasters) is handled the same way (`../srf-tf`, `-DSRF_TF_DIR=`). [FTXUI](https://github.com/ArthurSonzogni/FTXUI) 6 for the terminal viewer is downloaded too unless it is installed, so the first configure needs network access. Without Qt it prints `srf-viz: Qt6 not found — skipping the Qt viewer` and builds the rest. For faster builds add `-G Ninja` (`brew install ninja` / `sudo apt install ninja-build`).

| Option | Default | Builds |
|---|---|---|
| `SRF_BUILD_VIZ` | ON | Qt viewer → `build/qt/srf_viz_app` (skipped with a message if Qt6 is not found) |
| `SRF_BUILD_VIZ_WEB` | ON | Web viewer → `build/web/srf_viz_web` |
| `SRF_BUILD_VIZ_TUI` | ON | Terminal viewer → `build/tui/srf_viz_tui` |

### 4. Build

```bash
cmake --build build -j 4
```

### 5. Test

```bash
ctest --test-dir build --output-on-failure
```

You should see `100% tests passed, 0 tests failed out of 2` (`srf_viz_web_tests`: HTTP, WebSocket, JSON RPC; `srf_viz_tui_tests`: the terminal screens).

### 6. Try it

```bash
./build/web/srf_viz_web --port 8080
```

It prints `[viz-web] http://localhost:8080/  (robot 127.0.0.1:9000)`. Open <http://localhost:8080/> in a browser: the viewer page loads with its panels and an empty grid — it waits for a robot at `127.0.0.1:9000` (the default; nothing is running there yet). Stop it with Ctrl-C. To watch a robot, start one that listens for peers and point the viewer at it with `--robot HOST:PORT` — for example the [srf-simulator](https://github.com/dooboostore-robotics/srf-simulator#getting-started) demo:

```
./build/srf_simulator --server 9000                             # in srf-simulator
./build/web/srf_viz_web --robot 127.0.0.1:9000 --port 8080      # here
```

The terminal viewer attaches the same way (`./build/tui/srf_viz_tui --robot 127.0.0.1:9000`, `q` quits), and so does the Qt viewer if it was built (`./build/qt/srf_viz_app --server 127.0.0.1:9000`).

### 7. Use it in your project

Projects build their own viewer app — a `main` plus their own panels — inside the srf-viz build (see [Project plugins](#project-plugins)). With CMake's FetchContent, linking the web viewer library into your own gateway:

```cmake
cmake_minimum_required(VERSION 3.25)
project(my_viewer LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)

include(FetchContent)
set(SRF_BUILD_VIZ_TUI OFF)   # only what you use: web here
FetchContent_Declare(srf_viz GIT_REPOSITORY https://github.com/dooboostore-robotics/srf-viz.git GIT_TAG main GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(srf_viz)

add_executable(my_viewer main.cpp)              # e.g. a copy of src/web/main.cpp
target_link_libraries(my_viewer PRIVATE srf_viz::web)
```

Or as git submodules under `libs/` (what [srf-examples](https://github.com/dooboostore-robotics/srf-examples) does), engine first:

```bash
git submodule add https://github.com/dooboostore-robotics/srf-engine.git libs/srf-engine
git submodule add https://github.com/dooboostore-robotics/srf-viz.git libs/srf-viz
```

```cmake
add_subdirectory(libs/srf-engine)
add_subdirectory(libs/srf-viz)
target_link_libraries(my_viewer PRIVATE srf_viz::web)   # srf_viz::qt + srf_viz::qt_plugins (Qt) · srf_viz::tui + srf_viz::features_tui (terminal)
```

`GIT_TAG main` follows the latest commit; pin a commit hash for reproducible builds.

### 8. Troubleshooting

- **`srf-viz: Qt6 not found — skipping the Qt viewer`** — install Qt (`brew install qt` / `sudo apt install qt6-base-dev`) and configure again. With a CMake that is not from Homebrew, point it at Qt: `-DCMAKE_PREFIX_PATH="$(brew --prefix qt)"`.
- **The first configure hangs or fails at `srf_engine` or `ftxui`** — it is cloning them from GitHub. Check the network/proxy, or put a srf-engine checkout next to this repo (`git clone https://github.com/dooboostore-robotics/srf-engine.git ../srf-engine`).
- **It exits with `web: bind 실패` (bind failed)** — port 8080 is taken; use `--port 8081`.
- **The page loads but stays empty with `--robot`** — the robot is not listening at that address (it needs a server port, e.g. the simulator's `--server 9000`), or it uses a token (`--token-file`).
- **`CMake 3.25 or higher is required`** — install a newer CMake from [Kitware's APT repository](https://apt.kitware.com/) or with `pip install cmake`.
- **The machine slows to a crawl or the compiler gets killed during the build** — with the default Makefile generator, `-j` without a number starts every compile job at once, which is why the build commands here say `-j 4`. Raise the number if you have more cores and RAM (about 1 GB per job), or configure with `-G Ninja`, which picks a sensible number by itself.

## Qt viewer

Desktop viewer (Qt6 Widgets): TF, URDF meshes, map/costmap, scans, paths, logs, plugin panels (`teleop`, `diagnostics`, `apps` — the default list; `resources` from [srf-system-agent](https://github.com/dooboostore-robotics/srf-system-agent), `slam` and `navigation` from [srf-nav](https://github.com/dooboostore-robotics/srf-nav#viewer-plugins), `manipulator` from [srf-manipulation](https://github.com/dooboostore-robotics/srf-manipulation#viewer-plugin)), remote mode.

```bash
./build/qt/srf_viz_app --server 127.0.0.1:9000     # attach to a robot; --plugins a,b,… · --tab 3d|map|moveit
```

| Input | Action |
|---|---|
| `W/A/S/D` or arrow keys | Drive (publishes `cmd_vel`) |
| `Q` / `Z` | Drive speed ×1.25 / ÷1.25 |
| `F` | Follow robot |
| `C` | Overview camera |
| `Ctrl+[` / `Ctrl+]` | Collapse / expand the left / right panel |
| Goal tool: drag · drag the marker (`Shift` / `Ctrl`) · `Enter` | Place a 3D goal at the robot's height and set its heading · move it (height / heading) · send |
| Drag · wheel | Rotate · pan · zoom |

![Qt viewer attached to the recycling-ws simulator: map, costmaps, robot model, teleop panel](docs/images/qt.jpg)

With a costmap display on, `<global|local>_costmap/costmap_voxels` (`PointCloud2`) is drawn too: lethal points as a magenta shell, inflation as faint haze (CPU-drawn, no depth sorting). The HUD shows the robot's `x y z yaw`. The goal marker is filled and sent by a navigation panel (srf-nav).

Panels: [docs/qt-plugins.md](docs/qt-plugins.md).

## Web viewer

```bash
./build/simulator/srf_simulator --server 9000 &   # srf-simulator (or any robot) accepting peer connections on 9000
./build/web/srf_viz_web --robot 127.0.0.1:9000 --port 8080
# browser: http://localhost:8080/
```

Only this PC can open it. For a phone or another PC add `--bind 0.0.0.0`, then open the address and enter the 6-digit PIN the terminal shows (new at every start). It is plain HTTP: on a network you do not trust use an SSH tunnel instead — [docs/web.md](docs/web.md#opening-it-from-another-device).

![Web viewer, 2D: the recycling-ws map with zones and markers, the robot, the scan and plugin panels](docs/images/web-2d.jpg)

![Web viewer, 3D: the same robot with its URDF mesh, TF and map points](docs/images/web-3d.jpg)

**Several robots in one viewer**: robots tagged `name#id` get their own state, panels follow the focused robot, and the **2D 맵 / 3D 맵** views draw all of them over one floor map with a per-robot table of displays (TF · Scan · Points · Model · Plan · Local · Trail · Markers) — see [docs/web.md](docs/web.md#multiple-robots-2d-맵--3d-맵) and [multi-control-ws](https://github.com/dooboostore-robotics/srf-examples/tree/main/multi-control-ws).

![Web viewer, two robots on one floor map with a per-robot display table](docs/images/multi-robot-2d.png)

3D points (map, 3D map surface, point clouds) are drawn with WebGL on the GPU, falling back to Canvas 2D; the 3D map can also be drawn as boxes or faces (`Style`: `Points` · `Boxes` · `Mesh`, `Size (m)`). The `teleop` panel drives both wheeled and flying robots (sideways `U`/`O`, up/down `I`/`K`; wheeled robots ignore them). The web-only `teleop_drone` just raises the speed limit to 1.0 m/s.

A small C++ gateway (no Qt) serves the page and relays topics, commands and JSON RPC over WebSocket; every panel is a JS plugin (`www/plugins/*.js`) with a C++ side, `srf_viz::web::VizWebPlugin`, whose `configure()` adds the topics, RPCs and static folder the panel needs — the same shape as the Qt and terminal plugins. Details: [docs/web.md](docs/web.md#the-c-side--vizwebplugin).

The core page draws only the grid; the map layers are display plugins of the libraries that own the data — `map` (srf-map), costmaps · plan · goal (srf-nav `navigation`), `tf` with the robot model (srf-tf), `odometry` (srf-localization), the laser scan (lds03-srf). `srf_viz_web` alone therefore shows an empty grid next to the robot; a project gateway registers the plugins it needs (see [recycling-ws/viz/web/main.cpp](https://github.com/dooboostore-robotics/srf-examples/blob/main/recycling-ws/viz/web/main.cpp)).

## Terminal viewer (works over SSH)

```bash
./build/tui/srf_viz_tui --robot 127.0.0.1:9000      # ? keys · q to quit
```

Every feature is a plugin: `map`, `teleop` (`teleop_drone` on request), `topics`, `log`, `diagnostics`, `apps`; library features (navigation, SLAM, TF, odometry, markers, resources, devices) come from each library's `viz/tui`. `?` shows the keys of the current screen. It is drawn with [FTXUI](https://github.com/ArthurSonzogni/FTXUI); if FTXUI 6+ is not installed, it is fetched at build time. To write a plugin, see [docs/tui.md](docs/tui.md).


```text
 srf  ● 연결됨 127.0.0.1:9000                                                                   1-9 탭 · q 종료
토픽│주행│로그│진단
────┴────┴────┴─────────────────────────────────────────────────────────────────────────────────────────────────
 전체 OK · diagnostics_agg · ↑↓/jk 로 고르기
───────────────────────────────────────────────────────────────────────────────────┬────────────────────────────
 OK    Nodes OK                                                                    │ Nodes
   OK    node/arm_servo publisher 2 · service 5 · subscriber 5                     ├────────────────────────────
   OK    node/behavior_server publisher 1 · service 5 · subscriber 1               │ 값 없음
   OK    node/bt_navigator action_server 2 · publisher 2 · service 5 · subscriber 2│
   OK    node/cartographer_node publisher 4 · service 5 · subscriber 5             │
   OK    node/collision_monitor publisher 4 · service 5 · subscriber 6             │
   OK    node/controller_manager action_server 1 · publisher 6 · service 9 · subscr│
   OK    node/controller_server action_server 1 · publisher 2 · service 5 · subscri│
   OK    node/depth_processor publisher 5 · service 5 · subscriber 4               │
   …
```

*The terminal viewer's diagnostics tab, attached to the recycling-ws simulator.*

### Diagnostics panel (Qt · terminal · web)

![Web viewer diagnostics panel: overall state and every node](docs/images/web-diagnostics.jpg)

All three viewers have a `diagnostics` panel. It shows `diagnostics_toplevel_state` (the overall level) and the statuses from `diagnostics_agg`, grouped, when a [diagnostic_aggregator](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/nodes/diagnostic_aggregator.md) runs; without one it gathers `diagnostics` itself, latest per name, and marks a status STALE after 15 s without an update. Opening an entry shows its values; for a node (`node/<name>`) that is what it publishes, subscribes, serves and calls, its actions and its parameter values. Everything for it is in [plugins/diagnostics/](plugins/diagnostics): `qt/`, `web/` (the C++ plugin and `www/plugins/diagnostics.js`) and the model the Qt and terminal panels share, `srf_viz::DiagnosticsView` (`diagnostics_view.hpp`, target `srf_viz::diagnostics`). Its sources go into the core plugin libraries, so `register_web_plugins` · `register_qt_plugins` with `diagnostics` turns it on; the terminal screen is the `diagnostics` feature in [features/diagnostics](features/diagnostics).

### Apps panel (Qt · terminal · web)

Every App that publishes `srf/apps` (each srf app introduces itself every 2 s) gets a card: name, id, port, where it connects, when it was last heard, round-trip time per connection, rate, queue, drops and a one-minute trend, and how far its clock is from the viewer's (red when it is off — [clock-sync](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/clock-sync.md)). An App that goes silent fades out and disappears. Select an App to see the topics it publishes and subscribes to and the services it serves; a `!` marks a topic that several Apps publish or a service with two owners (usually the same App started twice). The viz itself is listed as an App too. Everything for it is in [plugins/apps/](plugins/apps) (`qt/`, `web/`) and [features/apps](features/apps) (terminal): (the C++ plugin and `www/plugins/apps.js`) and the model `srf_viz::apps` (`apps_view.hpp`, target `srf_viz::apps`). The panel is in the default plugin lists of the Qt viewer, the web viewer and the terminal viewer.

Opening a topic (web, Qt, terminal) shows what `ros2 topic info -v` shows: its publishers and subscribers in every App with node and QoS, and for each subscriber what that App received and dropped (queue full / too late), the age of the last message and missed deadlines. `?` means the App did not say or did not answer. It is asked only while the topic is open.

## Project plugins

A project keeps its own viewer app — its `main` plus its own plugins — in its own folder, and points srf-viz at it; the `CMakeLists.txt` in that folder is added to the build and links the core targets.

| Viewer | CMake variable | Link |
|---|---|---|
| Qt | `SRF_VIZ_PROJECT_DIR` | `srf_viz::qt`, `srf_viz::qt_plugins` |
| Web | `SRF_VIZ_WEB_PROJECT_DIR` | `srf_viz::web` |
| Terminal | `SRF_VIZ_TUI_PROJECT_DIR` | `srf_viz::tui`, `srf_viz::features_tui` |

```bash
cmake -S srf-viz -B build -DSRF_VIZ_WEB_PROJECT_DIR=/path/to/my-ws/viz/web
```

Examples: [docs/web.md › Building a project gateway](docs/web.md#building-a-project-gateway) · [docs/tui.md › Adding to a project app](docs/tui.md#adding-to-a-project-app).

## Robot meshes

The Qt and web viewers draw URDF meshes given as `package://<package>/<path>`, found as `packages[<package>]/<path>` in the viz App's own table (`Context::Options::packages`, which the App fills from its app.yaml with `srf_engine::AppConfig::load(path).packages()`). The web viewer fetches them from `GET /package/<package>/<path>`; paths that leave the package folder are refused. Meshes that can't be found are drawn with the URDF collision shapes. Nothing is read from the environment.

## Layout

```
include/srf_viz/qt/     Qt viewer public headers (srf_viz::qt, srf_viz::qt_plugins)
include/srf_viz/web/    web viewer gateway headers (srf_viz::web)
include/srf_viz/tui/    terminal viewer headers (srf_viz::tui; default features in features/ → srf_viz::features_tui)
src/qt/  src/web/  src/tui/      implementation and the stand-alone viewer executables (main.cpp); built-in Qt panels in src/qt/plugins/; terminal features in features/<name>/tui
plugins/<name>/                 Qt · web panels: qt/, web/ (+ shared model); now plugins/teleop/, plugins/teleop_drone/ (web only), plugins/diagnostics/, plugins/apps/
www/                    web viewer page: index.html, app.js (host API), style.css, plugins/*.js, vendor/
tests/                  unit tests
docs/                   qt-plugins.md · web.md · tui.md · images/
```

## Documentation

| Document | Contents |
|---|---|
| [Web viewer](docs/web.md) | Usage · screen · core plugins · WebSocket frames · JSON RPC · JS plugins and the host API · project gateways |
| [Qt viewer plugins](docs/qt-plugins.md) | Core panels · plugin registry · writing a panel |
| [Terminal viewer (TUI)](docs/tui.md) | Default plugins · writing a plugin · project apps |

## License

[MIT](LICENSE)
