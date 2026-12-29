English · [한국어](tui_KO.md)

# tui/ — terminal viewer

A viewer you can use over SSH on the robot, or on a device without a desktop. It is built on [FTXUI](https://github.com/ArthurSonzogni/FTXUI) with the OOP framework described in [tui-design.md](tui-design.md) (App · Window · Page · Menu · Dialog · View), and **every feature is a plugin**.

```bash
./build/tui/srf_viz_tui --server 127.0.0.1:9000 [--server HOST:PORT]... [--secret-key-file FILE] [--server-public-key KEY] [--config APP_YAML] [--plugins map,topics,log] [--title T] [--fixed-frame F] [--lang en|ko]
```

`?` shows the keys of the current screen; `q` · Ctrl+C quits (engine logs go to `$TMPDIR/srf_viz_tui.log` while it runs). `Ctrl+L` redraws everything if the terminal got garbled. `--server` defaults to `127.0.0.1:9000`, `--title` to `srf viz`, `--fixed-frame` to `map`; `--lang en|ko` sets the language of the screen (else the system language: `LC_ALL`, `LC_MESSAGES`, `LANG`), and the `L` key changes it at once until you quit; `--peer-port PORT` opens a port for other srf apps to attach through this viewer.

Only the cells that changed are written, at most ten times a second (plus once per key), and nothing when nothing changed — it is meant to be watched over SSH. If the locale says the terminal is not UTF-8 (`LANG=C`) or `TERM=dumb`, bars and boxes are drawn in ASCII; terminals without colour keep bold and inverse. Texts of other languages are sent as they are.

## Default plugins (src/tui/plugins/)

| id | What it does |
|---|---|
| `map` | Shared map (grid · costmap · scan · robots · paths) with layer toggles |
| `topics` | Topics of the chosen Apps (the others send nothing here), one group per App (`Enter` or `Space` on its name folds it); subscribes to **only the one** you open (rate · size · JSON) |
| `log` | `rosout` with level filter and alert |
| `diagnostics` | Overall state and every status |
| `apps` | One card per App that publishes `srf/apps`; `a` asks an App to connect to this viewer ([Connect to me](web.md)) |

With no `--plugins`, every plugin added with `by_default = true` is installed, in the order it was added.

Library features live in each library's `viz/tui` (target `<lib>::viz_tui`), with their screen-independent models in `viz/core` (`<lib>::viz_core`, shared with the Qt panel): e.g. srf-nav `NavigationTuiPlugin` · `SlamTuiPlugin`, srf-map `MapsTuiPlugin`, srf-tf `FramesTuiPlugin`, srf-system-agent `ResourcesTuiPlugin`, [srf-teleop](https://github.com/dooboostore-robotics/srf-teleop) `TeleopTuiPlugin` (`teleop` · `teleop_drone`).

## Writing a plugin

A plugin gets the `App` once in `install` and adds routes, main-menu lines, state cells and map layers (see any `viz/tui/*_plugin.cpp`, e.g. opencr-srf):

```cpp
#include "srf_viz/core/models/diagnostics/device_status.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/menus/go_menu.hpp"

class OpenCrTuiPlugin final : public srf_viz::tui::Plugin {
 public:
  [[nodiscard]] srf_viz::tui::PluginInfo info() const override { return {"opencr", "OpenCR"}; }
  void install(srf_viz::tui::App& app) override {
    status_ = std::make_unique<srf_viz::core::DeviceStatus>(app.store(), "OpenCR");  // core model (viz/core)
    app.navigator().route("opencr", [this](const srf_viz::core::Params&) { return std::make_unique<OpenCrPage>(*status_); });  // your srf_viz::tui::Page
    app.window().main_menu().add<srf_viz::tui::GoMenu>("c", "OpenCR", app.window(), [&app] { return app.navigator().make("opencr"); });
  }
 private:
  std::unique_ptr<srf_viz::core::DeviceStatus> status_;
};
```

Keep parsing and computation in a `core` class (no FTXUI) so the Qt panel and tests can use it; the page only draws.

### Bars, waves and other small figures

A `core::Line` may carry a value and a small figure next to its text. Put in the numbers; the viewer picks the width and lines up the columns of the whole page (never pad labels with spaces):

```cpp
lines.push_back({.text = tr("Battery"), .figure = core::Progress{0.73}, .value = core::percent(0.73), .note = "11.8 V"});
// Battery  ██████████████▌·····  73%  11.8 V
```

| Figure | Use it for | Looks like |
|---|---|---|
| `Progress{ratio}` | work or a level with a known end (battery, CPU, memory) | `█████▎····` |
| `Flow{}` | waiting for something with no known end; the only figure that moves by itself | `··░▒▓██···` |
| `Wave{values, top}` | a value whose recent course matters (Hz, latency, speed); `top = 0` puts the usual value in the middle | `▄▄▅▄▁▄▄█▄` |
| `Lights{tones}` | many things that are on or off; `Dim` is off | `● ● ○ ●` |
| `Journey{ratio}` | a robot on its way to a goal | `━━━●▸────○` |

`NaN` means unknown. `core::Trail` keeps the last 60 values for a wave, and `core::DeviceStatus::history(key)` already has them for every numeric diagnostics value of a device. For a counter that only grows, wave `core::steps(history)`.

### Adding to a project app

The project owns its `main`: the launcher + the default plugins + its own (like `src/tui/main.cpp`).

```cpp
#include <iostream>

#include "srf_viz/tui/plugins/default_tui_plugins.hpp"
#include "srf_viz/tui/launch/command_line.hpp"
#include "srf_viz/tui/launch/launcher.hpp"
#include "tui/opencr_plugin.hpp"  // opencr-srf's viz/

int main(int argc, char** argv) {
  const auto parsed = srf_viz::tui::CommandLine::parse(argc, argv);
  if (parsed.help || !parsed.error.empty()) {
    std::cerr << parsed.error << "\n" << srf_viz::tui::CommandLine::usage(argv[0]);
    return parsed.help ? 0 : 1;
  }
  srf_viz::tui::PluginRegistry registry;
  srf_viz::features::DefaultTuiPlugins::add_to(registry);
  registry.add("opencr", [] { return std::make_unique<opencr_srf::viz::OpenCrTuiPlugin>(); });
  return srf_viz::tui::Launcher(parsed.options, std::move(registry)).run();
}
```

```bash
cmake -S srf-viz -B build -DSRF_VIZ_TUI_PROJECT_DIR=/path/to/my-ws/viz/tui   # the CMakeLists.txt in that folder builds the app
```

```cmake
# my-ws/viz/tui/CMakeLists.txt
add_subdirectory(<opencr-srf>/viz ${CMAKE_CURRENT_BINARY_DIR}/opencr_srf_viz)
add_executable(my_viz_tui main.cpp)
target_link_libraries(my_viz_tui PRIVATE srf_viz::features_tui opencr_srf::viz_tui)
```
