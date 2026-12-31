English · [한국어](README_KO.md)

# srf-viz — SRF viewers

**See what your robot sees.** One robot, seen from three places: a browser, a desktop window, or text in a terminal over SSH. [See it on the site](https://dooboostore-robotics.github.io/viz).

![A 3D map of a room fills in as the robot looks around, in the web viewer](docs/images/front/hero.gif)

*The web viewer draws the map while the robot builds it. Simulation.*

| In the browser | On the desktop | Over SSH |
|---|---|---|
| <img src="docs/images/front/web.jpg" width="250" alt="3D map of a room in the web viewer"> | <img src="docs/images/front/qt.jpg" width="250" alt="3D map, zones and costmap in the Qt viewer"> | <img src="docs/images/front/tui.jpg" width="250" alt="Map and lidar drawn with characters"> |
| 2D and 3D maps, cameras and controls on one page, for one robot or several at once. Nothing to install on the device you look from. | The Qt viewer shows the map, costmaps, zones, robot model, 3D view and logs in one window. | The terminal viewer draws the map and the lidar with characters, right on the robot, with no display. |

## Try it: watch a robot drive

Get the simulator next to the viewer, start a robot and look at it from two places:

```bash
git clone https://github.com/dooboostore-robotics/srf-viz.git
git clone https://github.com/dooboostore-robotics/srf-simulator.git
for p in srf-viz srf-simulator; do
  cmake -S $p -B $p/build -DCMAKE_BUILD_TYPE=Release && cmake --build $p/build -j 4
done

# terminal 1: a robot drives for 10 minutes, and the desktop window
./srf-simulator/build/srf_simulator --headless --port 9000 --duration 600 &
./srf-viz/build/qt/srf_viz_qt --server 127.0.0.1:9000

# terminal 2: the same robot in text
./srf-viz/build/tui/srf_viz_tui --server 127.0.0.1:9000
```

The window and the terminal show the same robot, map and lidar. In the terminal `?` lists the keys and `q` quits.

First install the [prerequisites](#1-prerequisites). For the browser see [Web viewer](#web-viewer): the program in this repo shows topics, apps and an empty grid; the map and driving panels come from the plugins of the other libraries, as in [srf-examples](https://github.com/dooboostore-robotics/srf-examples#readme).

## What is inside

Three viewers for [SRF](https://github.com/dooboostore-robotics/srf#readme) robots: a **Qt** desktop viewer (3D and 2D map), a **terminal** viewer that works over SSH, and a **web** viewer served on `:8080` to any browser. All three attach to a robot (or the simulator) over srf's [PeerNetwork](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/peer-network.md) and draw only what the robot publishes — TF, URDF, maps, costmaps, scans, paths, logs — and every panel or tab is a plugin.

![Simulator (left, ground truth) and Qt viewer (right, topics published by the robot)](docs/images/vnc.png)

## Flow

```mermaid
flowchart LR
    R["robot<br/>srf-engine App"] <-->|"topics, services"| Q["Qt viewer"]
    R <-->|"topics, services"| T["terminal viewer"]
    R <-->|"topics, services"| G["web gateway<br/>srf_viz_web"]
    G <-->|"WebSocket"| B["browser"]
    P["plugins<br/>panels, tabs"] -.-> Q
    P -.-> T
    P -.-> G
```

What the three share, their threads, and one topic and one command from start to end: [architecture](docs/architecture.md).

## Getting started

Copy the blocks in order. Each one was run as written on macOS and on clean Ubuntu 24.04 and 26.04 machines.

### 1. Prerequisites

CMake 3.25 or newer, a C++20 compiler, git, zlib, zstd and libsodium (for srf-engine). The web and terminal viewers need nothing else, except OpenSSL 3 for [HTTPS](docs/web.md#https) (without it the web viewer has HTTP only); the Qt viewer needs Qt 6.4 or newer and is skipped without it.

**macOS** — the Xcode Command Line Tools (compiler, git, zlib) and [Homebrew](https://brew.sh):

```bash
xcode-select --install
brew install cmake zstd libsodium openssl@3
brew install qt        # optional: the Qt viewer
```

**Ubuntu 24.04 / 26.04**:

```bash
sudo apt update && sudo apt install -y build-essential cmake git zlib1g-dev libzstd-dev libsodium-dev libssl-dev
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

srf-viz needs [srf-engine](https://github.com/dooboostore-robotics/srf-engine): a checkout next to this repo (`../srf-engine`, or `-DSRF_ENGINE_DIR=/path`) is used, otherwise the first configure downloads it from GitHub (`-DSRF_ENGINE_GIT_TAG=main`). [srf-tf](https://github.com/dooboostore-robotics/srf-tf) (TF buffer and broadcasters) is handled the same way (`../srf-tf`, `-DSRF_TF_DIR=`). [FTXUI](https://github.com/ArthurSonzogni/FTXUI) 6.1.9 for the terminal viewer is downloaded too unless exactly that version is installed, so the first configure needs network access. Without Qt it prints `srf-viz: Qt6 not found — skipping the Qt viewer` and builds the rest. For faster builds add `-G Ninja` (`brew install ninja` / `sudo apt install ninja-build`).

| Option | Default | Builds |
|---|---|---|
| `SRF_BUILD_VIZ` | ON | Qt viewer → `build/qt/srf_viz_qt` (skipped with a message if Qt6 is not found) |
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

You should see `100% tests passed`: `srf_viz_core_tests`, `srf_viz_qt_tests`, `srf_viz_web_tests` (HTTP, WebSocket, JSON RPC), `srf_viz_tui_tests` (the terminal screens) and nine `srf_viz_*_js` tests of the web page's calculations. Without Qt the Qt test is left out, without `node` the nine.

### 6. Try it

```bash
./build/web/srf_viz_web --port 8080
```

It prints `[viz-web] http://localhost:8080/  (server 127.0.0.1:9000)`. Open <http://localhost:8080/> in a browser: the viewer page loads with its panels and an empty grid — it waits for an App at `127.0.0.1:9000` (the default; nothing is running there yet). Stop it with Ctrl-C. To watch a robot, start one that listens for peers and point the viewer at it with `--server HOST:PORT` — for example the [srf-simulator](https://github.com/dooboostore-robotics/srf-simulator#getting-started) demo:

```
./build/srf_simulator --port 9000                             # in srf-simulator
./build/web/srf_viz_web --server 127.0.0.1:9000 --port 8080      # here
```

The terminal viewer attaches the same way (`./build/tui/srf_viz_tui --server 127.0.0.1:9000`, `q` quits), and so does the Qt viewer if it was built (`./build/qt/srf_viz_qt --server 127.0.0.1:9000`).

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
- **It exits with `web: cannot use this address and port (another program has it?): 127.0.0.1:8080`** — port 8080 is taken; use `--port 8081`.
- **The page loads but stays empty with `--server`** — the App is not listening at that address (it needs a server port, e.g. the simulator's `--port 9000`), or it accepts only listed Apps (`--secret-key-file`, `--server-public-key`; the robot's log says which key was refused).
- **`CMake 3.25 or higher is required`** — install a newer CMake from [Kitware's APT repository](https://apt.kitware.com/) or with `pip install cmake`.
- **The machine slows to a crawl or the compiler gets killed during the build** — with the default Makefile generator, `-j` without a number starts every compile job at once, which is why the build commands here say `-j 4`. Raise the number if you have more cores and RAM (about 1 GB per job), or configure with `-G Ninja`, which picks a sensible number by itself.

## Qt viewer

Desktop viewer (Qt6 Widgets): TF, URDF meshes, map/costmap, scans, paths, logs, plugin panels (`diagnostics`, `apps` — the default list; `teleop` from [srf-teleop](https://github.com/dooboostore-robotics/srf-teleop), `resources` from [srf-system-agent](https://github.com/dooboostore-robotics/srf-system-agent), `slam` and `navigation` from [srf-nav](https://github.com/dooboostore-robotics/srf-nav#viewer-plugins), `moveit` and `manipulator` from [srf-manipulation](https://github.com/dooboostore-robotics/srf-manipulation#viewer-plugins)), remote mode.

```bash
./build/qt/srf_viz_qt --server 127.0.0.1:9000     # attach to an App; --plugins a,b,… · --tab 2d|3d|moveit
```

Also: `--lang en|ko` (else the choice made in the `EN`/`KO` box at the top right, which changes the open window at once, else the system language), `--fixed-frame F` (`odom`), `--no-plugins`, `--distance M` (3D camera), `--screenshot FILE` with `--duration SECONDS` (saves the window after that time and quits), `--peer-port PORT`. An unknown option is an error.

| Input | Action |
|---|---|
| `F` | Follow robot (its height too) |
| `C` or `R` | Overview camera |
| `Delete` | Clear the trail |
| `[` / `]` | Collapse / expand the left / right panel |
| Goal tool: drag · drag the marker (`Shift` / `Ctrl`) · `Esc` · `Enter` | Place a 3D goal at the robot's height and set its heading · move it (height / heading) · give up the drag · send |
| Drag · wheel | Rotate · pan · zoom |

![Qt viewer attached to the multi-control-ws simulator: map, costmaps, zones and markers, robot model, SLAM panel](docs/images/qt.jpg)

With a costmap display on, `<global|local>_costmap/costmap_voxels` (`PointCloud2`) is drawn too: lethal points as a magenta shell, inflation as faint haze (CPU-drawn, no depth sorting). The HUD shows the robot's `x y z yaw`. The goal marker is filled and sent by a navigation panel (srf-nav).

Panels: [docs/qt-plugins.md](docs/qt-plugins.md).

## Web viewer

```bash
./build/srf_simulator --port 9000 &   # srf-simulator (or any robot) accepting peer connections on 9000
./build/web/srf_viz_web --server 127.0.0.1:9000 --port 8080
# browser: http://localhost:8080/
```

Only this PC can open it. For a phone or another PC add `--bind 0.0.0.0`, then open the address and enter the 6-digit PIN the terminal shows (new at every start). It is plain HTTP; `--https` encrypts it, and lets the page use the camera and the sensors of a phone — [docs/web.md](docs/web.md#https).

![Web viewer, 2D: a saved map with zones and markers, the robot, its plan, the scan and the teleop panel](docs/images/web-2d.jpg)

![Web viewer, 3D: the same robot with its URDF mesh, TF and map points](docs/images/web-3d.jpg)

**Several robots in one viewer**: robots tagged `name#id` get their own state, panels follow the focused robot, and the **2D map / 3D map** views draw all of them over one floor map with a per-robot table of displays (TF · Scan · Points · Model · Plan · Local · Trail · Markers) — see [docs/web.md](docs/web.md#multiple-robots-2d-map--3d-map) and [multi-control-ws](https://github.com/dooboostore-robotics/srf-examples/tree/main/examples/multi-control-ws).

![Web viewer, two robots on one floor map with a per-robot display table](docs/images/multi-robot-2d.png)

3D points (map, 3D map surface, point clouds) are drawn with WebGL on the GPU, falling back to Canvas 2D; the 3D map can also be drawn as boxes, voxels or faces (`Style`: `Points` · `Boxes` · `Voxels` · `Mesh`, `Size`, `Min points`). Driving (panel and W/A/S/D keys) is the `teleop` plugin of [srf-teleop](https://github.com/dooboostore-robotics/srf-teleop); the stand-alone viewers here do not have it.

A small C++ gateway (no Qt) serves the page and relays topics, commands and JSON RPC over WebSocket; every panel is a JS plugin (a library's `viz/web/front/*.ts` built into one file, or a plain `.js`) with a C++ side, `srf_viz::web::VizWebPlugin`, whose `configure()` adds the topics, RPCs and static folder the panel needs — the same shape as the Qt and terminal plugins. Details: [docs/web.md](docs/web.md#the-c-side--vizwebplugin).

The core page draws only the grid; the map layers are display plugins of the libraries that own the data — `map` (srf-map), costmaps · plan · goal (srf-nav `navigation`), `tf` with the robot model (srf-tf), `odometry` (srf-localization), the laser scan (lds03-srf). `srf_viz_web` alone therefore shows an empty grid next to the robot; a project gateway registers the plugins it needs (see [recycling-ws/viz/web/main.cpp](https://github.com/dooboostore-robotics/srf-examples/blob/main/examples/recycling-ws/viz/web/main.cpp)).

## Terminal viewer (works over SSH)

```bash
./build/tui/srf_viz_tui --server 127.0.0.1:9000      # ? keys · q to quit
```

Every feature is a plugin: `map`, `topics`, `log`, `diagnostics`, `apps`; library features (driving, navigation, SLAM, TF, odometry, markers, resources, devices) come from each library's `viz/tui`. `?` shows the keys of the current screen. It is drawn with [FTXUI](https://github.com/ArthurSonzogni/FTXUI); if FTXUI 6.1.9 is not installed, it is fetched when you configure. To write a plugin, see [docs/tui.md](docs/tui.md).


![Terminal viewer: Apps and topics on the left, the 2D map with the scan in the middle, the plugin tabs on the right](docs/images/tui.png)

*Attached to the multi-control-ws simulator.*

### E-STOP and E-PAUSE (Qt · terminal · web)

The buttons are in the window that chooses the apps, at the top right. Both stop the whole robot, cancel everything it was doing, and let it take no command until a person resets it.

- **E-STOP** takes all torque away: the arm falls, the gripper lets go, the wheels roll freely. The reset gives the torque back at the pose the robot has then.
- **E-PAUSE** keeps the torque: the robot stops where it is and holds the arm and what is in the gripper.

It is one stop with two levels: an E-STOP goes over an E-PAUSE, and an E-PAUSE does nothing while the E-STOP is on.

They call `hardware/e_stop_trigger` with `0` (E-STOP) or `1` (E-PAUSE), and work for robots that serve it ([opencr-srf `EStopNode`](https://github.com/dooboostore-robotics/opencr-srf#e-stop)); the line of any other app says **No E-STOP**.

| | Web · Qt | Terminal |
|---|---|---|
| Open the window | the **Targets** button | `t` |
| Every connected robot, chosen or not | **E-STOP all** · **E-PAUSE all** under the list, or `!` · `P` | `!`, also without the window · `P` |
| One robot | **E-STOP** · **E-PAUSE** at the end of its line, or `e` · `p` | `e` · `p` |
| Reset, robot by robot | hold the filled button for 1 s, or `r` | `r` |

A filled button is on. A short press always stops, also while it is on already: who presses in a hurry never gives the arm its torque back.

Which robots are chosen as targets does not matter, and a press does not change it. A press on one robot is for that app, by its id. If its app starts again within 10 s of the press, the new one is stopped too; "E-STOP all" also stops every robot that starts within 10 s. Qt and the terminal have one line per name: with two robots of one name, the button in that line stops both.

- The state shown is the one the robot reports, never a guess from the click. A robot that went silent is **unknown**, with its last state; one that did not answer the press says to switch it off at its power switch. The button is software and needs the network.
- A reset is refused while the robot still ends a goal, or while something still commands a motion (a slider that is held, a stick, another program). The line says which: let go, and reset again after 2 s.
- The state is only in that window. `!` in the terminal opens it, so you see what the robots answered.
- A robot that has an E-STOP but is not connected to this viewer is **unknown**, and one that just attached is **not known yet**; its button is grey. An App without an E-STOP says so.
- "팔 멈추기" (stop arm) and "주행 멈추기" (stop driving) in the panels stop only that motion and lock nothing.

### Diagnostics panel (Qt · terminal · web)

![Web viewer diagnostics panel: overall state and every node](docs/images/web-diagnostics.jpg)

All three viewers have a `diagnostics` panel. It shows `diagnostics_toplevel_state` (the overall level) and the statuses from `diagnostics_agg`, grouped, when a [diagnostic_aggregator](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/nodes/diagnostic_aggregator.md) runs; without one it gathers `diagnostics` itself, latest per name, and marks a status STALE after 15 s without an update. Opening an entry shows its values; for a node (`node/<name>`) that is what it publishes, subscribes, serves and calls, its actions and its parameter values. Everything for it is in [src/qt/plugins/diagnostics](src/qt/plugins/diagnostics) (with its model, `diagnostics_view.hpp`), [src/web/plugins/diagnostics](src/web/plugins/diagnostics), [src/web/front/src/plugins/diagnostics.ts](src/web/front/src/plugins/diagnostics.ts) and [src/tui/plugins/diagnostics](src/tui/plugins/diagnostics). `register_web_plugins` · `register_qt_plugins` with `diagnostics` turns it on.

### Apps panel (Qt · terminal · web)

Every App that publishes `srf/apps` (each srf app introduces itself every 2 s) gets a card: name, id, port, where it connects, when it was last heard, round-trip time per connection, rate, queue, drops and a one-minute trend, and how far its clock is from the viewer's (red when it is off — [clock-sync](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/clock-sync.md)). An App that goes silent fades out and disappears. Select an App to see the topics it publishes and subscribes to and the services it serves; a `!` marks a topic that several Apps publish or a service with two owners (usually the same App started twice). The viz itself is listed as an App too. Everything for it is in [src/qt/plugins/apps](src/qt/plugins/apps) (with its model, `apps_view.hpp`), [src/web/plugins/apps](src/web/plugins/apps), [src/web/front/src/plugins/apps.ts](src/web/front/src/plugins/apps.ts) and [src/tui/plugins/apps](src/tui/plugins/apps). The panel is in the default plugin lists of the Qt viewer, the web viewer and the terminal viewer.

Opening a topic (web, Qt, terminal) shows what `ros2 topic info -v` shows: its publishers and subscribers in every App with node, class and QoS, and for each subscriber what that App received and dropped (queue full / too late), the age of the last message and missed deadlines. `?` means the App did not say or did not answer. It is asked only while the topic is open.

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

The Qt and web viewers draw URDF meshes given as `package://<package>/<path>`, found as `packages[<package>]/<path>` in the viz App's own table (`Context::Options::packages`, which the App fills from its app.yaml with `srf_engine::AppConfig::load(path).packages()`). The web viewer fetches them from `GET /package/<package>/<path>`; paths that leave the package folder are refused. Nothing is read from the environment.

The 2D map, the 3D view and the MoveIt view draw the same thing: for every `<visual>` its mesh (binary STL, or COLLADA, `.dae`, with the colours of its materials), or its box / cylinder / sphere (`qt/robot_model.hpp`; web: `host.urdfVisuals()`, `src/web/front/src/draw/urdf_mesh.ts`). Its colour is the `<material>` colour of the URDF, else one by link name (wheel, lidar, camera, body), a little brighter. A mesh of another kind or one that can't be read is replaced by the collision shapes of its link (a 3 cm box if it has none), and one line says which file and why: at the bottom of the view in Qt, at the top on the web, where a click tries again. The 3D and MoveIt views draw the mesh as it is (on a 2 mm grid above 20,000 triangles in WebGL on the web, and above 2,000 in Qt, which paints on the CPU). The 2D map, and a browser without WebGL, use a coarse copy: a 12 mm grid, finer for small parts (down to 3 mm) as long as the part stays under 900 triangles. Collision shapes appear only with the Collision button.

## Layout

```
include/srf_viz/qt/     Qt viewer public headers (srf_viz::qt, srf_viz::qt_plugins)
include/srf_viz/web/    web viewer gateway headers (srf_viz::web)
include/srf_viz/tui/    terminal viewer headers (srf_viz::tui; default plugins → srf_viz::features_tui)
src/qt/  src/web/  src/tui/      implementation and the stand-alone viewer executables (main.cpp); built-in panels in src/{qt,web,tui}/plugins/<name>/
src/web/front/          web viewer page: src/ (TypeScript, index.html) + assets/ (style.css, pin.html, vendor/) → build.sh → artifacts/web/, what the viewer serves
tests/                  unit tests
docs/                   architecture.md · tui-design.md · qt-plugins.md · web.md · tui.md · images/
```

## Documentation

| Document | Contents |
|---|---|
| [Architecture](docs/architecture.md) | How the three viewers are divided · what they share · where a plugin fits · threads |
| [Web viewer](docs/web.md) | Usage · screen · core plugins · WebSocket frames · JSON RPC · JS plugins and the host API · project gateways |
| [Qt viewer plugins](docs/qt-plugins.md) | Core panels · plugin registry · writing a panel |
| [Terminal viewer (TUI)](docs/tui.md) | Default plugins · writing a plugin · project apps ([design notes](docs/tui-design.md)) |

## License

[MIT](LICENSE)
