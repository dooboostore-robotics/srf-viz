English · [한국어](architecture_KO.md)

# Architecture

> **Summary**: Three viewers — web, Qt, terminal — each an SRF App of its own that attaches to a robot, subscribes to its topics and calls its services. They share calculations in `srf_viz::core` and get every panel from plugins. Using them: [web](web.md), [Qt plugins](qt-plugins.md), [terminal](tui.md). How the terminal viewer is built inside: [tui-design](tui-design.md).

## Parts

```mermaid
flowchart LR
    R["srf-engine<br/>topics and services<br/>of the robot"]
    subgraph W["Web"]
        G["gateway<br/>srf_viz::web"] <-->|"HTTP, /ws/topic · service · action"| B["page in the browser<br/>src/web/front/src/index.ts"]
    end
    R <--> G
    R <--> Q["Qt viewer<br/>srf_viz::qt"]
    R <--> T["Terminal viewer<br/>srf_viz::tui"]
    C["srf_viz::core<br/>no screen, no Qt"]
    G -.->|uses| C
    Q -.->|uses| C
    T -.->|uses| C
```

| Part | Code | What it does |
|---|---|---|
| core | `include/srf_viz/core`, `src/core` | What does not depend on a screen: store, commands, map calculations, menu and dialog rules, models, 3D and graph calculations |
| web gateway | `src/web`: `VizWeb`, `ContextLink`, `HttpServer`, `WebRpc` | Serves the page, turns topics into WebSocket frames and back, turns JSON RPC into service calls. Draws nothing |
| web page | `src/web/front/src` | Keeps the values per robot, draws 2D · 3D, gives plugins the `host` API |
| Qt viewer | `src/qt`: `Viz`, `VizWindow`, `VizModel`, `MapView2D`, `SceneView`; `src/qt/window`: the parts `VizWindow` puts together (`SidePanes`, `ViewTabs`, `SceneViews`, `ControlPanel`, …); `src/qt/scene` and `src/qt/map`: the 3D scene and the 2D map, whose `SceneView` and `MapView2D` order the layers that are drawn (`layers/`) and the tools of the mouse (`tools/`); `src/qt/drawing`: what these two share | `VizModel` holds the core store, the Apps and their TF (`AppFrames`), the table of topics (`app_topics/`) and the diagnostics of all in one (`MergedDiagnostics`), the views draw what it gives |
| terminal viewer | `src/tui`: `App`, `Window`, `Page` | Draws with FTXUI what the core store and models hold |
| panels | `src/{qt,web,tui}/plugins/<name>`, `src/web/front/src/plugins/<name>.ts` | The panels that ship with srf-viz |

### What the three share

| Viewer | Uses from `srf_viz::core` |
|---|---|
| terminal | nearly all of it: `Store`, `services/` (`TopicService`, `ServiceService`, `ActionService`), `Robots`, `map/`, `presentation/`, `models/` |
| Qt | `Store` (the last values), `Robots` (who is there, the targets, the reference ★) and `DriveChannel` (driving goes to the targets, one left out is stopped), as the terminal, and single pieces: `block_mesh`, `fill_choice`, `point_boxes`, `time_chart`, `worker`, `models/topics`, `models/apps/{app_card,app_clock}`; the 3D map panel of srf-map also `splats` and `hole_fill`. |
| web gateway | `models/topics` (topic details and counters), `services/goal_watch` (whether a goal has ended) |
| web page | no C++. The same calculations exist again in JavaScript: `point_boxes.js`, `hole_fill.js`, `mesh3d.js`, `splats3d.js`, `plugins/fill_choice.js`, the chart (`models/TimeChartModel.ts`) |

### Where a plugin fits

A plugin is one C++ class per viewer. The App's `main` puts the ones it wants into that viewer's registry; the viewer creates them at start.

```mermaid
flowchart LR
    M["main of the App"] -->|"add(id, factory)"| REG["plugin registry"]
    REG --> W["web<br/>configure(VizWebHost)"]
    REG --> Q["Qt<br/>initialize(VizHost)"]
    REG --> T["terminal<br/>install(App)"]
    W --> JS["JS module in the browser<br/>default[name](host, entry)"]
```

| Viewer | Base class | It can add | Shipped here |
|---|---|---|---|
| web | `srf_viz::web::VizWebPlugin` | topics to forward, RPC methods, a static folder; its JS adds panels, views, overlays and map tools | `diagnostics`, `apps` |
| Qt | `srf_viz::qt::VizPlugin` | docks, tabs, overlays on the 2D and 3D views | `diagnostics`, `apps` |
| terminal | `srf_viz::tui::Plugin` | pages, main menu lines, state cells, map layers | `map`, `topics`, `log`, `diagnostics`, `apps` |

The panels of other libraries (driving, navigation, map, arm …) live in those libraries' `viz/` and are added the same way.

## Threads

Topic callbacks run on the threads of srf-engine. No viewer draws there.

| Viewer | Threads of its own | How a value reaches the screen |
|---|---|---|
| web gateway | one that accepts, one per connection that reads, one per browser that writes, two for RPC (one for slow calls), one that looks at the robot connection every 0.25 s | the callback encodes the message and puts it into the queue of each browser |
| Qt | the Qt thread, short ones from `run_in_background` | the callback swaps a `shared_ptr` under a lock; the Qt thread repaints on a 33 ms timer |
| terminal | the screen thread, two workers for calls and goals, two more for cancels, one that asks whether a goal has ended (only while one runs) | the callback fills a `TopicSlot`; the screen thread reads it every 0.1 s and at every key |

Panels keep service calls off the screen thread with `run_in_background` (Qt) or `ServiceService` and `ActionService` (terminal); the answer comes back to the screen thread. `run_in_background` asks the App that was the reference (★) when it was called. Closing the window wakes the calls that still wait, ends them, then removes the plugins.

## Flow

One topic and one command in the web viewer:

```mermaid
sequenceDiagram
    participant R as robot
    participant G as gateway
    participant B as browser
    R->>G: topic message
    Note over G: encode, put into the queue<br/>of each browser
    G->>B: frame (kFrameTopic)
    B->>G: JSON RPC {id, method, params}
    G->>R: service call
    alt the service answers
        R-->>G: response
        G-->>B: {id, ok: true, result}
    else it fails or the method is unknown
        G-->>B: {id, ok: false, error}
    else nothing within 10 s
        Note over B: the promise is rejected
    end
    opt the robot goes away
        G->>B: {type: robot, connected: false}
        Note over G: forgets the kept latched values
    end
```

- **A slow browser** does not hold up the others: each has its own queue of 256 messages. When it is full, large and then old messages go first; latched and `keep_all` topics are kept longer. The JSON answers of calls and the end of an action are never dropped (its feedback may be): a browser that leaves 4096 of them waiting is disconnected, and its page connects again.
- **A browser that connects late** gets the last value of every latched topic at once.
- **The gateway goes away**: the page tries again every second.

## Messages

This repository defines no topic, service or action. It uses the messages of [srf-engine](https://github.com/dooboostore-robotics/srf-engine) (`srf_engine/msgs.hpp`). The frames and JSON between the gateway and the browser are in [web.md](web.md#websocket-frames).
