English · [한국어](web_KO.md)

# Web viewer (web/)

> **In one line**: a small C++ gateway (`srf_viz_web`) that attaches to the robot, serves the page over HTTP, and relays topics, commands and RPC over WebSocket. With **just a browser** and nothing to install, you can view maps, 3D, scans and URDF, set goals, drive, and edit map markers and schedules. Every panel is a JS plugin.

![Web viewer — map, scan and plugin panels](images/web.png)

*The web viewer attached to the simulator demo (`srf_simulator --port 9310`). Left: Topics (actual Hz); center: map + scan + TF; right: plugin tabs.*

## When to use it

- To view the robot from a laptop, tablet or phone with nothing to install (on the same network, with `--bind 0.0.0.0` and a PIN: [Opening it from another device](#opening-it-from-another-device))
- When several people watch the same robot at once (many browsers → one gateway → one robot connection)
- When you need an **editing UI**, e.g. for map markers and zones or schedules
- When you want to add a project-specific panel as a single JS file

If you need desktop performance or MoveIt-style panels, use the [Qt viewer](../README.md#qt-viewer); if all you have is an SSH terminal, use the [TUI](tui.md). For a comparison, see the [viz overview](../README.md).

## Diagram

```mermaid
flowchart LR
  subgraph BROWSER["Browser (one or more)"]
    APP["app.js<br/>Map · 3D · Topics"]
    PLG["plugins/*.js<br/>diagnostics · apps<br/>(+ library / project panels)"]
    PLG -- "host API" --> APP
  end
  subgraph GW["srf_viz_web (gateway)"]
    HTTP["HttpServer<br/>page, plugins.json, static files,<br/>package meshes, three WebSockets"]
    LINK["ContextLink<br/>topics ↔ frames"]
    RPC["WebRpc<br/>JSON RPC, two workers"]
    CTX(("Context<br/>+ PeerNetwork"))
    HTTP --- LINK --- CTX
    HTTP --- RPC --- CTX
  end
  ROBOT["Robot SRF app<br/>(--port 9000)"]
  APP <-- "binary: kFrameTopic(1) ↓ / kFramePublish(2) ↑" --> HTTP
  APP <-- "text: JSON RPC · events · robot status" --> HTTP
  CTX <-- "PeerNetwork (TCP)<br/>topic subscriptions · services · actions" --> ROBOT
```

## Usage

```bash
cmake --build build --target srf_viz_web -j 4
./build/web/srf_viz_web --server 192.168.0.10:9000            # → http://localhost:8080/
./build/web/srf_viz_web --server 127.0.0.1:9310 --port 8110 --bind 0.0.0.0   # phones and other PCs too, with the PIN
```

| Option | Default | Meaning |
|---|---|---|
| `--server HOST[:PORT]` | `127.0.0.1:9000` | App to attach to (port defaults to 9000 if omitted or invalid) |
| `--secret-key-file FILE` | — | This gateway's secret key ([how to make one](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/peer-network.md#keys-one-pair-per-app)), needed for a robot with security on |
| `--security on\|off` | — | wins over everything below. Without it, a viewer that only attaches turns security on when a key was given on the command line; else it does what `network.security` of `--config` says; else it is on when the file has any security field, and off when not. With `--peer-port`: what `network.security` says, off when not written; a key or any security field (`secret_key_file`, `clients`, …) without a word about security is an error |
| `--server-public-key KEY` | — | That App's public key (`mC4v…8Xs=`) |
| `--config APP_YAML` | — | app.yaml with a `network` section: `secret_key_file`, `servers`, `apps`, and in `clients` the Apps that may connect to `--peer-port` |
| `--port PORT` | `8080` | Web server port (1–65535) |
| `--bind ADDRESS` | `127.0.0.1` | IPv4 address to listen on. The default is this PC only; `0.0.0.0` opens it to other devices, which must enter the PIN |
| `--https FOLDER` | — (HTTP) | Serve over HTTPS only, with the certificate in this folder ([HTTPS](#https)) |
| `--make-certificate FOLDER` | | Make that folder once and stop. `--name NAME_OR_IP` (repeatable) adds a name or an address to the certificate |
| `--www DIR` | `artifacts/web/` in the source tree | Static files folder (`share/srf/viz-web` when installed) |
| `--peer-port PORT` | `0` (off) | Peer port that other srf apps (e.g. object-detector) connect to through this gateway; they reach the robot's topics, services and actions without a second robot connection |
| `--lang en\|ko` | system language | Language of the terminal texts (`LC_ALL`, `LC_MESSAGES`, `LANG`; anything but Korean is English) |
| `-h`, `--help` | | Usage |

Unknown arguments are an error. Unlike the `srf` command, it does not read the `SRF_SERVER` environment variable.

### Language

The page is in English or Korean: `?lang=en` or `?lang=ko` in the address, else the language of the browser. The `EN`/`KO` select box at the top right (also on the PIN page) changes it at once, without loading the page again, and keeps the choice in the address. The texts of every language are inside the program (`configs/lang/*.yaml`, served as `/lang.json`; the page takes its list of languages from there): after an update, rebuild and restart the viewer. `--lang` is only for the terminal of the gateway; two browsers may show different languages at the same time.

### Opening it from another device

```bash
./build/web/srf_viz_web --server 192.168.0.10:9000 --bind 0.0.0.0
```

The terminal shows the addresses to open and a random 6-digit PIN, new at every start. A browser on another device gets the PIN page first; after the right PIN it stays logged in until the viewer restarts (then the PIN page comes back by itself).

- The PIN is written to the terminal itself (`/dev/tty`), not to stdout: it does not end up in a redirected log, a topic, `rosout` or a web response. Started without a terminal (a service, `ssh host command` without `-t`), it is not shown and only this PC can open the viewer.
- This PC (`http://localhost:PORT` or `http://127.0.0.1:PORT`) is not asked for the PIN. An SSH tunnel (`ssh -L 8080:localhost:8080 pc`) counts as this PC: whoever has it can log in to the PC anyway, and it is encrypted.
- Wrong PINs: after 5 from one address, or 20 from all addresses together, each further try waits 1, 2, 4 … seconds (at most 5 minutes per address, 1 minute overall), so guessing gets about 1,440 tries a day out of 1,000,000. Open sessions and this PC never wait. Someone who keeps guessing can keep *new* logins from other devices out; use this PC then, the terminal shows the address that is guessing.
- One check in `HttpServer::admit` covers every request — static files, `/plugins.json`, `/package`, the WebSocket. The `Host` must be an IP address, `localhost` or this PC's name (also with `.local`), and the `Origin` must be this server's own (`http://` or `https://`, as it was started, and the same host), so a page of another site opened in your browser cannot reach the robot (cross-site WebSocket, DNS rebinding).

### HTTPS

A browser gives a page the camera, the microphone, motion sensors and the position only over HTTPS (or on `localhost`). HTTPS also keeps the PIN and everything else from anyone listening on the network. It is off until you ask for it.

```bash
./build/web/srf_viz_web --make-certificate secrets/https   # once
./build/web/srf_viz_web --server 192.168.0.10:9000 --bind 0.0.0.0 --https secrets/https
```

Phones open `https://<name of the PC>.local:PORT/`: the terminal shows it with the SHA-256 fingerprint of `authority.crt` (only names and addresses that are in the certificate are shown), and it stays the same when the address of the PC changes. The first command makes the folder (its parent must exist) and stops. If the folder is already there, it changes nothing and says so.

| File | |
|---|---|
| `server.key` | Secret: the key of the server. Only your user can read it (0600, the folder 0700); never copy or commit it |
| `server.crt` | The certificate of the server, for `localhost`, `127.0.0.1`, `::1`, the name of this PC, that name with `.local`, and what `--name` gave. Valid for 823 days (an iPhone refuses more than 825) |
| `authority.crt` | The certificate to install on phones. Public |

The authority signs this one certificate and its key is thrown away without ever being written, so nobody can make another certificate that your phone would trust because of it. The authority certificate also names the only hosts it is good for (critical name constraints).

- The PIN is asked as over HTTP. The session cookie is `Secure` and has the prefix `__Host-`.
- The same port answers plain HTTP only with a redirect to `https://`: no page, no login.
- A page of the viewer opens only by IP address, `localhost` or the name of this PC. Another name given with `--name` is in the certificate, but the `Host` check still refuses it.
- `.local` needs mDNS: the PC answers it (macOS does, on Ubuntu `avahi-daemon`) and the network lets it through (some office and guest networks do not). Where it does not work, open the viewer by IP address: put the address in the certificate with `--make-certificate secrets/https-ip --name 192.168.0.5`, and make a new folder when it changes. A new folder has a new `authority.crt`: install that one and remove the old one from the phones.
- The folder must be outside every folder that the viewer serves (its pages, plugins and packages); the viewer does not start otherwise.
- A connection has 5 seconds in all for the handshake and its request. At most 64 connections wait before the login; one more drops the oldest one of the address that has the most, and one of this PC only when there is no other. Pages that are already open are not counted.
- It needs OpenSSL 3 when the viewer is built (`libssl-dev` on Ubuntu). Without it the viewer is built with HTTP only, and `--https` ends with an error.

**Installing it on an iPhone, once.** These steps follow Apple's way of installing a certificate; they have **not been tried on a real iPhone yet**.

1. Get `authority.crt` onto the phone. The sure way is to send the file yourself (AirDrop, mail). Or open `https://<name of the PC>.local:PORT/certificate` in Safari; it works before the login. Safari warns that it does not know the site yet: show the details and visit it anyway.
2. If you downloaded it, compare the SHA-256 fingerprint on the phone with the one in the terminal of the viewer (`--make-certificate` printed the same one) before you install it, and do not install it when they differ: whoever controls the network could have handed you another certificate. Guides on the web say where it is on the phone: Settings → Profile Downloaded → More Details → the certificate → Fingerprints; Apple's own pages do not describe that screen, and we have not seen it ourselves. To see it on the PC again: `openssl x509 -in secrets/https/authority.crt -noout -fingerprint -sha256`.
3. Settings → General → VPN & Device Management → the downloaded profile "srf-viz …" → Install.
4. Settings → General → About → Certificate Trust Settings → turn on "srf-viz …".
5. Open `https://<name of the PC>.local:PORT/` in Safari and enter the PIN. There must be no warning now.

To take it back, remove the profile in VPN & Device Management.

### Screen

| Area | Contents |
|---|---|
| Top bar | WebSocket status (robot connection status when no robot App is connected) and, at the right end next to ◨, the **target picker** "Targets [★ robot1#9b9993 +1 ▾]" (see *Targets* below). `Fit` and **follow (F)** sit in the 2D · 3D tools strip; the cursor coordinates are on the map info line next to "★ robot x y z yaw" |
| Middle: what is drawn | Switched in each view: the tool line above the 2D and 3D view and the App table inside it. Grid (core) + what the display plugins add: Map (srf-map), Global/Local costmap · Plan · Local plan (srf-nav), Robot model · URDF visual/collision · TF axes · Axes · Joint axes (srf-tf), Odom · Odometry filtered · Robot trail (srf-localization), Laser scan (lds03-srf), Map zones / markers (srf-map) … With no plugin only the grid is drawn. |
| Left: App Topics | One block per App chosen in the target picker, with a box that draws that App in 2D · 3D; a click on its name folds it. A chosen App that is away stays, with a red dot. Under each App, the topics it publishes: a subscribe toggle (off: that topic is no longer received from that App), the name and the Hz. A topic a plugin waits for and no App publishes is under the viz itself, marked `nobody publishes it`. Click a name for details (image below) |
| Left: Topics | The gateway's topics with kind, source (core / plugin name), live Hz and a subscribe toggle, while no App is known. Hidden when empty |
| Center | `2D` / `3D` tabs (plugins can add tabs) |
| Right | Plugin tabs |

| Input | 2D map | 3D |
|---|---|---|
| Drag | Pan | Left: rotate, right/Shift: pan |
| Wheel | Zoom | Zoom |
| Click | Goes to the plugin map tool that is active (srf-nav: goal, Initialpose Estimate, waypoints when a mode is selected in Navigation) | — |
| `F` | Toggle follow robot | 〃 |
| `[` / `]` | Fold / unfold the left / right side | 〃 |
| `PageUp` / `PageDown`, `Shift`+wheel | — | Raise / lower the point looked at |

Driving keys (W/A/S/D …) come with the `teleop` plugin of [srf-teleop](https://github.com/dooboostore-robotics/srf-teleop).

The top left of both views shows the robot's pose (`x y z yaw` of `base_link` in `map`, or in `odom`, marked, when there is no `map → odom`). Heights come from TF; roll and pitch are ignored. Follow in 3D follows the robot's height too.

### The address holds what you see

Every view choice is in the query (the router of SWC, plugins: `host.router`), so a reload or the same link in another browser shows the same screen. Only what differs from the default is written. A choice of several repeats its name: `targets=pak&targets=pa23`. A link with any query is taken as it is: what it does not say is the default. The bare address opens what this browser showed last (one `localStorage` entry, `srf.view`). The router of SWC reads and writes the address, always with `replace`, so Back still leaves the page.

| Name | What it holds |
|---|---|
| `view` · `tab` | Tab in the middle (always written) · tab on the right |
| `displays` | Displays and tool buttons switched away from their default: `displays=map&displays=-grid` |
| `follow=0` · `cam3=yaw,pitch,distance,z[,x,y]` · `cam2=scale[,x,y]` | Follow off · 3D and 2D camera. While following, the point looked at is not written |
| `targets` | Robots picked by hand, the reference ★ first. A link that names robots picks them as command targets too |
| `off.<robot>` · `hide.<view>` | Columns switched off in the robot table (`*` = the robot is not drawn) · robots not drawn in that view |
| `views` · `left=0` · `right=0` | Tabs opened or closed · side columns folded |
| `topicsoff` · `topic.<key>` | Topics switched off (the gateway stops them for every browser) · topic picked in a topic field |
| `dots` · `surface` · `fill.<robot>` · `floor` · `markersoff` | 3D dot size · 3D map style and box size (`surface=Boxes&surface=0.03`), or voxel size and min points (`Voxels`, `0.1`, `3`) · holes of the loaded 3D map to fill, by diameter in m · floor map · hidden markers and zones (srf-map) |
| `cameraoff` · `cameraoff.<app>` | Cameras and camera panes switched off (realsense-srf) |

Robots are written by name, because the `#id` changes at every start. Two apps with the same name share one entry. `fill.<robot>` only changes what this screen draws, never the robot or the map file. A name nobody reads is dropped, and names like `token`, `pin` or `password` are refused. Values come from whoever made the link, so check them and never put them in `innerHTML`.

### Multiple robots (2D map / 3D map)

When several Apps connect to one gateway (tagged `name#id`), the page keeps a registry per App: last values, TF, display switches. Every App is shown as `name#id` (`host.appLabel`; the name is the App's network name and is never renamed). The built-in **Apps** tab lists every App; every App (no robot / tool distinction — the viz server, probe and tui are Apps too) gets a **Target** checkbox and **★ Reference** button (the same state as the header picker), **2D** / **3D** (make it ★ and open the map tab) and a draw toggle. A restarted App's old id is merged into the new one. **Find apps** lists beacons that are not connected (rpc `apps/discover`, which also reports the peer port for the hint). When the ws has no built-in 2D/3D views (`builtin_views` empty, e.g. multi-control-ws) the Apps plugin registers one **2D map** and one **3D map** (`host.addSceneView({mode})`) — there are no per-robot views: the maps draw the robots picked as targets in the header.

**Add an App.** At the bottom of the same picker are the Apps this viewer connects to (`PeerNetwork::add_server` and the rest, rpc `app/add_server` · `app/remove_server` · `app/connect_server` · `app/disconnect_server`). **Add an App** lists the Apps found on this network, and takes an address, a name and, with security on, the public key of the other App. It shows the public key of this viewer, which the other App needs in its `network.clients`. "Connect next time too" writes the server in `network.servers` of the `--config` file (comments stay); without `--config` it lasts until the viewer stops. **Remove** takes it out of the file as well; **Disconnect** does not change the file. The Qt viewer has the same in its target picker, the terminal viewer not yet.

**Connect to me.** The other way round: an App is asked to connect to this viewer (rpc `app/ask_to_connect`, service `app/add_server` of that App). The button is on each server this viewer knows, and **Ask another App to connect to me** does it for an App found on the network or an address: the viewer connects to it, asks, and leaves again. When the App has come, the viewer drops its own connection to it. When it cannot come, the reason is shown and the connections are as before. Without `--peer-port` the viewer opens a port that the system chooses on all network interfaces, until it stops; behind a firewall give `--peer-port` and let that port through. With `network.security: true` each side needs the other in its `network.clients`. With security off it works without keys: anyone on the network may ask such an App the same, and may connect to the open port of the viewer. It lasts until that App restarts. The address is the one this computer has on the way to the App, so it does not work through NAT. The Qt viewer has the same list in its target picker; in the terminal viewer it is in the Apps tab.

**Targets and reference ★.** The header picker (a custom popup layer, not a native select) lists every connected App by name (no robot distinction): ☑ target · ★ reference · ● live / ○ gone · `name#id` · rtt · last seen, with **Select all** and **Select none** (keeps only the ★); ↑↓ · Space (check) · `*` / Enter (★) · Esc. The page picks a first target by itself: never an App that receives nothing (a router), nor this viewer itself as soon as another App is there. A target that was only picked by itself leaves again when an App of the address connects. When a person has used the views or panels already (a press, the wheel, a key; a press in the header, on the left or on a tab does not count) or drives, it stays with the ★, and the App of the address that connects is no target: a robot that was sent somewhere keeps getting the cancel and the stop. While Apps are connected there is at least one target and exactly one reference, which is always a target (clicking ★ on an unchecked row checks it). The choice is kept by App **name** in the address (`targets`). Commands to **all targets**: teleop (WASD, buttons — `host.publishTwistToTargets`), stop, navigation cancel, SLAM start/stop, map load/unload, collision toggle (`host.callServiceToTargets`). Commands to the **reference only**: initial pose, goal, waypoints, path preview, map save/delete/copy, device panels (`host.callService` / `host.publish` default) — with a toast "→ robot1(…) only (reference ★)" when several robots are targets (`host.noteReferenceOnly`). Each right panel starts with one line "→ ★ robot1(…) +1" instead of a per-panel App selector. The map follows the reference; its label gets ★, other targets a bold outline.

![2D map: robot table, floor map and markers](images/multi-robot-2d.png)

| Bottom-left: **robot table** | |
|---|---|
| Row | One **target** robot (robots not picked in the header are not in the table and not drawn). First box "All" turns the whole robot on / off in this view. ★ marks the reference; a plugin can add a note under the name (`host.setViewAppExtra` → `{note, tone}`) |
| Columns | One box per display, per robot: TF (+ Axes) · Scan · Points · Model · Plan · Local · Trail · Markers (only the displays that exist). The boxes are the same values as the per-App toggles on the left. The second header row turns a whole column on or off for every robot (`All` = every robot) |
| Persistence | Both the "All" boxes (per view, by robot name) and the columns are kept in the address (`hide.<view>`, `off.<robot>`). By default every target is drawn |

| Bottom-right: **floor map** | |
|---|---|
| One map | A plugin with a map (srf-map) draws one floor map for all the robots (`host.setMapSource`): `undefined` = each robot its own map, an `origin` = that robot's live map, `'static'` = a fetched map drawn once by an overlay with `once: true`. Overlays marked `mapLayer: true` follow it |
| Common maps | Maps with the same origin · id on two or more robots are listed first as "common" |
| Slot | `host.addSceneControl(element)` puts a plugin's box there |

Views that show one robot (such as a Camera view) use the first App when none is chosen.

![3D map](images/multi-robot-3d.png)

## Core plugins

| id | Tab | What it does | Topics / RPC used |
|---|---|---|---|
| `diagnostics` | Diagnostics | Overall state and the grouped statuses of `diagnostic_aggregator`, or `diagnostics` gathered per name when none runs; entries open to their values ([diagnostics.ts](../src/web/front/src/plugins/diagnostics.ts)) | `diagnostics`, `diagnostics_agg`, `diagnostics_toplevel_state` |
| `apps` | Apps | Dashboard: one card per App that publishes `srf/apps` (name, id, port, round-trip time, rate, queue, drops, one-minute trend, clock offset); select one for its topics, subscriptions and services ([apps.ts](../src/web/front/src/plugins/apps.ts)) | `srf/apps` topic, `apps/detail` RPC |
| `resources` | Resources | Machine status and the web terminal — moved to [srf-system-agent](https://github.com/dooboostore-robotics/srf-system-agent)'s `viz/web` (`srf_system_agent::viz::register_web_plugins(registry, {"resources"})`, target `srf_system_agent::viz_web`); it adds the `system/*` RPCs and the `system/terminal/out` topic | |
| `teleop` | Teleop | Direction buttons, STOP, speed sliders and the driving keys — moved to [srf-teleop](https://github.com/dooboostore-robotics/srf-teleop)'s `viz/web` (`srf_teleop::viz::register_web_plugins(registry, {"teleop"})`, target `srf_teleop::viz_web`) | publishes `cmd_vel_teleop` |
| `markers` | `Map markers · zones` | Place, draw, edit and save markers and zones — moved to [srf-map](https://github.com/dooboostore-robotics/srf-map)'s `viz/web` (`srf_map::viz::register_web_plugins(registry, {"markers"})`, target `srf_map::viz_web`); it adds the `markers/upsert`·`remove`·`save` RPCs | |
| `scheduler` | `Schedule` | Action goals at set times, like crontab — moved to [srf-scheduler](https://github.com/dooboostore-robotics/srf-scheduler)'s `viz/web` (`srf_scheduler::viz::register_web_plugins(registry, {"scheduler"})`, target `srf_scheduler::viz_web`); it adds the `scheduler/call` RPC and the `scheduler/status` topic | |

- The navigation panels (`slam`, `navigation`, `mapeditor`) and their RPCs (`nav/*`) are web plugins of [srf-nav](https://github.com/dooboostore-robotics/srf-nav#viewer-plugins): a project gateway adds them with `srf_nav::viz::register_web_plugins(registry, {"slam", "navigation"})`. The Map panel (`maps`: load, save, delete, copy) and the `map/*` RPCs come from [srf-map](https://github.com/dooboostore-robotics/srf-map#viewer-plugin). `navigation` also draws the costmaps, plan, goal and waypoints and owns map clicks (goal, Initialpose Estimate, waypoints).
- The core draws only the grid. The other map layers are display plugins of the libraries that own the data (no panel, so no tab): `map` — [srf-map](https://github.com/dooboostore-robotics/srf-map) (`srf_map::viz::register_web_plugins(registry, {"map"})`), `tf` — [srf-tf](https://github.com/dooboostore-robotics/srf-tf) (TF axes, URDF robot model), `odometry` — [srf-localization](https://github.com/dooboostore-robotics/srf-localization) (odom, filtered, trail), and the laser scan in lds03-srf's `lds03` panel.
- `srf_viz_web` enables `diagnostics, apps`; a project gateway adds `teleop`, `map` / `markers`, `tf`, `odometry`, `scheduler` … from the libraries.
- If a plugin creates no panels, its tab disappears.

Markers and zones placed for real (a project with a map_marker node):

![Map markers and zones (web Viz)](images/map_markers.png)

## Architecture and how it works

### WebSocket frames

A page has three WebSockets, so that a large map or a camera on one does not hold up a command on another. Each has its class in `src/web/channel/`.

| Address | Class | What goes over it |
|---|---|---|
| `/ws/topic` | `TopicChannel` | Topics both ways, `listen`, `apps`, the state of the robot |
| `/ws/service` | `ServiceChannel` | JSON RPC: `host.callService`, `ServiceService` |
| `/ws/action` | `ActionChannel` | JSON RPC of `ActionService`: goals, cancelling, their progress and result |

`?page=` (32 hex digits, new at every connection) says which three belong together (`WebPage`). It is not a secret and opens nothing: each socket passes the PIN and the `Origin` check for itself. When one of the three goes, the page has left: calls that still wait are dropped, and the others are closed after at most one second. Until then what the page still sent on them is read, because a tab closes its three in any order, but only stops and topic messages that do not move the robot are done.

**Order.** Every call says how many messages the page had sent on each socket before it (`"sent":[topic, service, action]`), and runs when all of those are here. Services and actions wait in one line, so an `arm/stop` (service) does not overtake the `moveit/execute` (action) before it.

**Stops.** A method added with `WebRpc::add_stop_service` or `add_action_cancel` (`e_stop/press`, `arm/stop`, `moveit/cancel`, `nav/cancel`, …) does not wait for what is still on its way. What the page sent before the stop and has not been done yet is not done any more: a call is refused, also when it already stands in the line of a worker (`teleop/start` behind a slow call), and a topic message that arrives after the stop is dropped when its sender marked it as one that moves the robot (`kWebMoves`). The page marks every `Twist` that is not zero and every `JointState`; for others the sender says so, `host.publishString(topic, text, { moves: true })`. A `Twist` of zero is never marked and never dropped. `e_stop/press` is for every page: what any page had sent until then is refused too, and it does not even wait for a topic message that is just being published. A method added with `add_query_service` (reading, choosing what the page sees) is not refused: it does not move the robot.

The frames are **binary** or **text**:

| Direction | Type | Contents |
|---|---|---|
| Gateway → browser | binary `kFrameTopic = 1` | Topic message. body = `[u8 type][u16 topic_len][topic][u8 kind][payload]` (same `net_protocol.hpp` definition as PeerNetwork, minus the length prefix) |
| Browser → gateway | binary `kFramePublish = 2` | Published by the browser (`cmd_vel_teleop` Twist, JointState …). The gateway publishes to its local Context → PeerNetwork → robot. Twist uses `QOS_CMD_VEL`, String `QOS_KEEP_ALL`, Image `QOS_SENSOR_DATA`, everything else `QOS_DEFAULT` |
| Gateway → browser | binary `kWebPart = 100` | One 64 KiB part of a message over 256 KiB (or of a smaller one of the same topic that waits behind it): `[u8 100][u32 number][u32 offset][u32 total][bytes]`. Small topics go in between; `app.js` puts the parts together and the topic callback runs once. |
| Browser → gateway | byte `kWebMoves = 101` | In front of a `kFramePublish` that moves the robot, see Stops above |
| Browser → gateway | text | `{"type":"listen","fresh":…,"topics":[…]}`: the `on_demand` topics this browser shows now |
| Browser → gateway | text | `{"type":"apps","names":[…]}`: the targets of this browser (App names). The gateway joins the choices of all browsers and receives only from those Apps. An App nobody chose sends only `srf/apps` and the `from_all` topics (the maps for the picker of the floor map) |
| Gateway → browser | text | `{"type":"incoming","items":[{topic, origin, part}]}`: large messages on their way from the robot. `{"type":"changed","topic","origin"}`: an `on_demand` topic changed while this browser did not listen |
| Both | text | JSON RPC requests and responses, RPC events, robot status `{"type":"robot","connected":true}` |

`kind` is the message type number: Twist 1, String 2, TF 3, Scan 4, Imu 5, Odometry 6, JointState 7, Grid 8, Path 9, Diagnostics 10, Log 11, Pose 12, PoseCov 13, Empty 14, Bool 15, Rpc 16, Image 17, ParameterEvent 18, MapMarkers 19, DiagnosticStatus 20, PointCloud2 21, NavSatFix 22, CameraInfo 23, Mesh 24, ServiceEvent 25, TransitionEvent 26, Joy 27, JoyFeedback 28, BatteryState 29, Audio 30 (1–63 reserved for SRF, 64–255 user types).

### Forwarded topics (forward_topics)

On startup the gateway subscribes to a default list and forwards it to browsers:

`tf`, `tf_static`, `robot_description`, `joint_states` (the core TF buffer and URDF helpers, shared by panels), `diagnostics`, `rosout`

- Each plugin adds the topics it reads in `configure()` with `host.add_topic` (source = plugin name): `map` and `map_markers` (srf-map), costmaps · `plan` · `local_plan` · `goal_status` · `slam_status` and the `map_*` / `collision_status` strings (srf-nav), `odom` · `odometry/filtered` (srf-localization), `scan` (lds03-srf), `imu` (opencr-srf); `srf/apps` (apps, with the `apps/detail` RPC), `diagnostics_agg` · `diagnostics_toplevel_state` (diagnostics).

- A project main adds `{name, kind, QoS}` to `VizWebOptions::forward_topics` (same name overrides; source `project`).
- Browser plugins can also add topics at runtime via the RPC `topic/register` (source = plugin name).
- For **latched** QoS topics (maps, status strings, `tf_static` …) the gateway holds the last value and sends it **immediately even to browsers that connect late** (`tf_static` arrives split per publisher, so up to 64 of them are kept). The cache is cleared when the robot disconnects.
- **`on_demand`** latched topics (the mesh and splats of a loaded map, tens of MB) go only to browsers that listen, once each: nothing is sent before the style is chosen, and coming back to it sends nothing again. The gateway subscribes at the first listener and then stays subscribed, so a changed map is fetched again even if nobody looks.
- High-rate topics are thinned to the display rate: `joint_states` 30 Hz, `odom`·`odometry/filtered` 20 Hz, `local_plan` 10 Hz. `tf` is not: each node sends its own transforms in it. With no browser connected, frames are not even built.

Strings in binary payloads use a `u16` length; from 65535 bytes on, `0xFFFF` + `u32` length (same as the engine's `rpc_codec`).

### JSON RPC

Low-rate commands (maps, parameters, actions) go as JSON RPC in text frames. The gateway turns them into **local/remote SRF service calls** on a worker thread; long ones (map copy, whole messages) have a second one, so other commands do not wait. Up to 256 wait in a line; then the oldest is refused, never a stop. When only stops wait, one that is the same as a waiting one (method, App, values) is refused: the waiting one does it. The answer of a method added with `add_message_service` comes as a binary frame.

```jsonc
// request (browser → gateway)
{"id": 7, "method": "params/get", "params": {"node": "planner_server", "names": ["expected_planner_frequency"]}, "sent": [12, 6, 0]}
// response
{"id": 7, "ok": true,  "result": { ... }}
{"id": 7, "ok": false, "error": "unknown method: foo"}
// a goal (a method added with add_action): the answer says if it was accepted, then its progress and its end come with the id of the request
{"id": 8, "ok": true, "result": {"accepted": true, "goal_id": "…"}}
{"goal": 8, "feedback": {"distance_remaining": 3.2}}
{"goal": 8, "ok": true, "result": { ... }}
{"goal": 8, "ok": false, "error": "the goal is in a wall"}
```

| method | params | SRF service / action called |
|---|---|---|
| `topic/list` | — | gateway topic list (`name, kind, source, subscribed, qos, stats, stats_short, attention, muted`) |
| `topic/register` | `name, kind, qos(default/sensor/latched/command/keep_all), source, subscribe, on_demand` | add a topic to forward to browsers |
| `topic/subscribe`, `topic/unsubscribe` | `name, app` | toggle the subscription; with `app` (a name) only forward or stop that App's |
| `topic/detail` | `name` | publishers and subscribers in every App |
| `app/info` | `app` (`name#id`, all 16 digits) | `srf/apps/<id>` of that App: what it publishes, subscribes to and serves |
| `viz/self` | — | name and id of the gateway's own App |
| `params/get` | `node, names: [...]` | `<node>/get_parameters` |
| `params/set` | `node, parameters: {name: value}` (reads the current type first to preserve int/double) | `<node>/set_parameters` |
| `params/describe` | `node, names: [...]` → `descriptors: {name: {type, read_only, description}}` (read-only parameters are rejected by `params/set` with a reason) | `<node>/describe_parameters` |
| `rl/reload` | — | `rl_nav_controller/reload` |

Plugins add their own methods in `configure()` — e.g. srf-nav's `nav/*` (navigate_to_pose, compute_path_to_pose, navigate_through_poses, compute_path_through_poses, cancel) and `map/*` (load, save, delete, unload, slam_mode, image, image_put); see [srf-nav](https://github.com/dooboostore-robotics/srf-nav#viewer-plugins).

A request may carry `app` (`name#id`): the call goes to that App only; with a node (`pak:arm`) it is refused with the reason. Requests are limited to 1 MiB; each of the two queues holds 256 (oldest dropped on overflow). The default response timeout on the browser side is 10 s.

## Extending — plugins

### What a plugin gives: `PluginDefinition`

The `default` of the file is a list: for each name in `/plugins.json` a function that gives a `SrfViz.PluginDefinition` (one file, one or more plugins, always the same form). The page builds the tabs from it and tells the plugin when its screens are seen. A file without the name says so on the screen.

| Member | What it is |
|---|---|
| `main` | The tab in the middle: `{ title, factory, connected, disconnected }` and the options of `addView` (`id`: the name of the plugin when left out) |
| `menu` | The panel in its tab on the right: the same four and the options of `addPanel`. A list for several panels in one tab |
| `overlays` | What is drawn over 2D and 3D, see `addOverlay` |
| `api` | For other plugins: `host.plugin(name).api` |
| `placed()` | Once, when `main` and `menu` have their places |

```
the page is loaded        the function(host, entry), then placed()
the tab is opened first   factory(host) → connected(host, element)
another tab, or closed    disconnected(host, element)
the tab again             connected(host, element)      factory is called once
```

`factory` gives the element itself (made with SWC, a custom element of your own, a plain one), so the page does not know its tag. A text is HTML: it becomes the `innerHTML` of a `div`, and `connected` gets that `div`. What would run in it is taken out first (`script`, `iframe`, `on…`, `javascript:`, see `utils/safe_html.ts`): give buttons their click with `addEventListener` in `connected`. Names and messages of other programs still belong in `textContent`. The name of an element starts with its library (`lds03-srf-panel`, `srf-viz-apps`): a page has one list of them (`customElements`), and with the same name in two plugins the second would show the screen of the first. `test_built.py` checks it. Timers and drawing go into `connected` and end in `disconnected`. What has to be heard while the tab is not shown (records, overlays) is subscribed in the function itself.

### The panels of a library, in TypeScript

A library keeps the sources of its web panels in `viz/web/front/` (the C++ side stands in `viz/web/`) and the result, **one** file, in `artifacts/viz/web/<library>.js` (`srf-scheduler` → `srf_scheduler.js`). It is committed, so a robot without Node serves it as it is. The file holds the plugins by name: the page calls `default[name](host, entry)` with the name in `/plugins.json` (the id in the registry). [srf-scheduler](https://github.com/dooboostore-robotics/srf-scheduler/tree/main/viz/web/front) is a complete one.

`viz/web/front/index.ts` (the start; more files next to it as you like):

```ts
import { elementDefine, innerText, onConnectedBody } from '@dooboostore/simple-web-component';
import { t } from 'srf-viz/i18n';

interface Battery extends HTMLElement { show(volts: number): void }

const defineBattery = (w: Window) => {
  const tagName = 'my-battery-panel';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class BatteryImpl extends w.HTMLElement implements Battery {
    @onConnectedBody
    render() { return `<div class="field"><label>${t('my-battery.voltage')}</label><div class="value">-</div></div>`; }

    @innerText('.value')
    show(volts: number) { return `${volts.toFixed(2)} V`; }
  }
  return tagName;
};

type BatteryHost = { subscribe(name: 'battery_status', callback: (message: { data: string }) => void, options: SrfViz.TopicOptions): () => void } & SrfViz.Host;

class BatteryPlugin implements SrfViz.PluginDefinition {
  private volts = 0;
  private stop = () => {};

  readonly menu: SrfViz.PluginMenu<Battery> = {
    title: t('my-battery.battery'),
    factory: ({ window }) => window.document.createElement(defineBattery(window)),
    connected: (host, battery) => {
      const timer = host.window.setInterval(() => battery.show(this.volts), 500);
      this.stop = () => host.window.clearInterval(timer);
    },
    disconnected: () => this.stop(),
  };

  constructor(host: BatteryHost) {
    host.subscribe('battery_status', (message) => { this.volts = JSON.parse(message.data).voltage; }, { kind: 2, qos: 'latched' });
  }
}

export default { battery: (host: BatteryHost) => new BatteryPlugin(host) };
```

`viz/web/front/` is a `pnpm` project of its own: `package.json`, `pnpm-lock.yaml`, `pnpm-workspace.yaml` and `build.mjs`, which runs esbuild (copy the four from another library and change the name) and `tsconfig.json`, for the editor and the type check:

```json
{ "extends": "../../../../srf-viz/src/web/front/tsconfig.json", "include": [".", "../../../../srf-viz/src/web/front/src/types"] }
```

- What srf-viz serves is imported and not copied into the file: SWC as `@dooboostore/simple-web-component`, the parts as `srf-viz/i18n`, `srf-viz/util`, `srf-viz/device_status` (`DeviceStatus`: what one device says of itself in `diagnostics`), `srf-viz/points3d`, `srf-viz/mesh3d`, `srf-viz/splats3d`, `srf-viz/scene3d` (a 3D canvas of a tab: `parts` draws meshes, `primitive` a collision shape), `srf-viz/tip_handle` (the handle at the tip of an arm), `srf-viz/fill_choice` …. SWC runs once for the page and all plugins (`/swc.js`). `/vendor/…` (`/vendor/xterm/xterm.mjs`) is imported by its address.
- What another library exports from its `viz/web/front/index.ts` is imported by the name of its folder and stays in its own file: `import { InitialPose } from 'srf-map'` → `/srf_map.js`, `import { ArmWays } from 'openarm-srf'` → `/openarm_srf.js`. That folder stands next to this one, and the viewer has to serve it.
- `SrfViz.Host` (`src/web/front/src/types/window.d.ts`) is the type of `host`. A name that srf-viz no longer has fails the build, and so does the global `window` or `document` in a plugin: take `host.window` and `host.window.document`.
- Build: `pnpm install`, then `pnpm build` in `viz/web/front/` (srf-viz and the packages checkout next to the library). `build.mjs` there bundles `index.ts` into one file with the esbuild of the library. Its plugin `srfViz`, from `srf-viz/src/web/front/esbuild_plugin.mjs`, checks the types and keeps out what srf-viz serves. With `srf_viz_web_library(<web target>)` in its `viz/CMakeLists.txt` CMake does it when a `.ts` changed, where Node, `pnpm` and the packages checkout are there, and `ctest` (`<web target>_built`) fails when the committed file is not from these sources.
- The C++ side gives `artifacts/viz/web` to `add_www` and names `/<library>.js` as the module, the same for every panel of the library.
- The panels of an app are made the same way, in its `viz/web/`: `srf_viz_web_library(<web target> <folder of the app>)` in CMake, `options.overlay_root` = its `artifacts/viz/web`, and `/<app>.js` as the module ([multi-control-ws](https://github.com/dooboostore-robotics/srf-examples/tree/main/examples/multi-control-ws/viz/web)).
- An npm package that only this library needs: `pnpm add <package>` in its `viz/web/front/`. It goes into the file of the library.

### Writing a JS plugin

A plain `.js` file needs no build. Its `default` is the same list. `www/plugins/battery.js`:

```js
import { row, setLevel } from './util.js';

export default {
  battery(host, entry) {
    let volts, last = 0;
    const show = () => volts && setLevel(volts, `${last.toFixed(2)} V`, last < 11 ? 'bad' : 'ok');

    // with kind given, the gateway registers a subscription even for topics it doesn't know yet (2 = String; assumes the robot publishes a JSON string)
    host.subscribe('battery_status', (msg) => { last = JSON.parse(msg.data).voltage; show(); }, { kind: 2, qos: 'latched' });

    return {
      menu: {
        title: 'Battery',
        factory: () => {                             // when the tab is opened first
          const box = host.window.document.createElement('div');
          volts = row(box, 'voltage');
          return box;
        },
        connected: show,
      },
      overlays: [{                                   // draw over the map (tool: a button above the view)
        key: 'battery_text', label: 'Battery',
        draw2d(ctx, { worldToScreen }) {
          const pose = host.robotPose();
          if (!pose) return;
          const p = worldToScreen(pose.x, pose.y);
          ctx.fillText('BAT', p.x + 12, p.y - 12);
        },
      }],
    };
  },
};
```

The browser fetches `/plugins.json`, `import()`s each `module` and calls `default[name](host, entry)`. A file whose `default` has no such name is an error on the screen, the other plugins stay. `/plugins.json` lists only what the gateway main put into the registry.

### The C++ side — `VizWebPlugin`

Each web plugin is also a C++ class, the same shape as the Qt (`srf_viz::qt::VizPlugin`) and terminal (`srf_viz::tui::Plugin`) plugins. `VizWeb::initialize()` creates every registered plugin and calls its `configure(VizWebHost&)` before it starts serving, so the plugin's topics, RPCs and files are in place for the first browser:

| `VizWebHost` | What it does |
|---|---|
| `add_topic(TopicSpec)` | Forward a topic to the browser (merged into `VizWebOptions::forward_topics`; same name → replaced) |
| `rpc()` | The `WebRpc` — add handlers for this plugin's browser calls. A service goes in with `add_service`, what stops the robot with `add_stop_service`, what only reads with `add_query_service`, what answers with one large message with `add_message_service`, a goal of an action with `add_action`, its cancel with `add_action_cancel` (its handler gives the answer and a function that is asked until the goal is over) |
| `add_www(folder)` | Serve a static folder. Lookup order: `overlay_root` (the app's www) → plugin folders (in the order added) → core www |
| `add_lang(folder)` | The folder with the texts of the plugin (`default.yaml`, `ko.yaml` …). Then the title in `VizWebPluginInfo` may be a key |
| `context()` | The gateway's `srf_engine::Context` |

```cpp
#include "srf_viz/web/viz_web_plugins.hpp"

class BatteryWebPlugin final : public srf_viz::web::VizWebPlugin {
 public:
  BatteryWebPlugin() : VizWebPlugin({"battery", "Battery", "/plugins/battery.js"}) {}
  void configure(srf_viz::web::VizWebHost& host) override {
    host.add_www(BATTERY_WWW_DIR);  // holds plugins/battery.js
    host.add_topic({"battery_status", srf_engine::net::Kind::String, srf_engine::QOS_LATCHED});
  }
};

registry.add("battery", [] { return std::make_unique<BatteryWebPlugin>(); });
```

A plugin that only needs its JS (no topics, RPCs or folder of its own) is registered with the one-line helper `registry.add("battery", "Battery", "/plugins/battery.js")`. Registration order is the tab order; adding an id again replaces it in place. A library can ship a plugin this way — e.g. the hardware drivers [realsense-srf](https://github.com/dooboostore-robotics/realsense-srf), [lds03-srf](https://github.com/dooboostore-robotics/lds03-srf) and [opencr-srf](https://github.com/dooboostore-robotics/opencr-srf) each carry a `viz/web` plugin whose `configure()` adds the driver's own folder of files.

### host API

| Function | What it does |
|---|---|
| `addPanel(title, options)` → `HTMLElement` | Create a collapsible panel in this plugin's tab and return its body element (options: see `addPanel` under targets) |
| `addRow(parent, label, value?)` → value element | One label-value row |
| `addView({id, title, apps, closable = true, open, tools, key})` → `{tab, panel, activate(), open(), close(), setTitle()}` | New view tab in the tab strip at the top of the center column. Every view is closable by default (×; closing hides the tab, the panel stays; the **+ ▾** menu at the right end of the strip reopens it) — pass `closable: false` only to pin one. The last open view cannot be closed. Open/closed is kept in the address under `key` (default `id`). `open: false`: starts closed (only in **+ ▾**). `tools`: `true` = the 2D · 3D toggle strip (Fit · follow · Grid + `addOverlay` tools) under the tab strip while this view is active, `[{label, key}]` = this view's own setting toggles, none = no tools strip. `apps`: `'scene'` (2D · 3D: the robot table bottom-left) or `'none'` |
| `view(id)` · `views()` · `removeView(id)` | An open or closed view by id, all of them, take one away |
| `addOverlay({key, label, color, visible, tool, order, order3d, bounds(), draw2d(ctx, {worldToScreen, screenToWorld, scale, view, width, height}), draw3d(ctx, {project3d, camera, width, height})})` → dispose function | Draw over the 2D and 3D map. `key` makes it switchable and `tool` gives it a button above the view (always give one with `visible: false`, else nothing can switch it on); a key with no draw is a plain toggle others read via `settings`. Smaller `order` draws first (map 10, costmaps 20, plan 30, scan 40, TF 45, odom 46, goal 50, default 60, robot 80). `bounds()` → `{minX, minY, maxX, maxY}` is what `Fit` fits |
| `captureMapClick(cb)` | Receive left clicks on the 2D map as `cb({x, y}, event)`; `null` releases |
| `addMapTool({active(), down(world, e), move(world, e), up(world, e), cancel()})` → dispose function | Press-drag-release on the 2D map while `active()` is true (srf-nav goal / Initialpose Estimate / waypoints). `cancel` instead of `up`: a second finger, the browser broke the press off, the view is not seen any more, or the window lost the focus — nothing may be sent then. One press at a time, also with two 2D views |
| `add3dTool({active(), down(pointer, e) → bool, move(pointer, e), up(pointer, e), cancel()})` → dispose function | Press-drag-release on the 3D view: a tool whose `down` returns true takes the drag (otherwise orbit / pan). `pointer` = `{x, y, onPlane(z) → {x, y} \| null, heightAt(x, y) → z \| null}` (srf-nav 3D goal). `cancel` as above |
| `subscribe(name, cb, {kind, qos, onDemand}?)` → dispose function | Receive a topic. Called once immediately if a last value exists. `onDemand`: only while this callback is there (large latched topics) |
| `router` | The router of SWC: this plugin's view choices in the address (above). `getSearchParams().getAll(name)`, `replaceUpsertSearchParam({ name: [values] })`, `[]` = default |
| `latest(name)` | Last value of a topic |
| `registerTopic({name, kind, qos, source, subscribe, onDemand})`, `receiveTopic(name, on)`, `refreshTopics()` | Manage gateway topics |
| `receivingText(name, origin?)` | `from the robot: 40%` or `to the screen: 40%` while a large message of that topic is arriving, else `''` |
| `callService(name, request, { timeoutMs = 10000, app }?)` → `Promise` | Call a service (rejects on failure). `app` = a robot tag `name#id` to call that robot instead of the focused one |
| `apps()` · `appLabel(origin)` · `setAppVisible(origin, on)` · `reference()` · `setReference(origin)` · `drawingApp()` | Connected Apps `{origin, name, id, visible, label}`, their label `name#id`, the draw toggle, the reference ★ (set it — also makes it a target), and the App an overlay is being drawn for (inside `draw2d` / `draw3d`) |
| `targets()` · `isTarget(origin)` · `setTarget(origin, on)` · `selectAllTargets()` · `selectNoTargets()` · `targetsText()` | The header targets (tags), edit them (the last target cannot be removed; "none" keeps only ★), and the "★ robot1(…) +1" text. `targetChanges` and `references` tell of a change |
| `window` | The window of the page. Use it instead of the global `window` and `document`: `host.window.document`, `host.window.setInterval`, `define(host.window)` |
| `references` · `targetChanges` · `cleared` | `Observable`s of core, `subscribe(…)`: ★ changed (its tag; let go of what the old one said, after that `subscribe` gives the last values of the new one), targets or ★ changed, the connection is lost and all values are gone |
| `callServiceToTargets(name, request, { timeoutMs }?)` → `Promise<[{origin, value} \| {origin, error}]>` · `noteReferenceOnly(what)` | The same service call to every target at once; toast that a command goes to ★ only |
| `addPanel(title, {route, routeNote, allApps})` | `route: 'targets'` when the panel's commands go to every target (Teleop · SLAM · Navigation) — default `'reference'`; `routeNote` is appended to the "→ ★ …" line; `allApps: true` = no line |
| `setAppLinks(map)` | `Map(origin → {rtt_ms})` for the picker's rtt column (the Apps plugin feeds it) |
| `subscribe(name, cb, {allOrigins: true})` | `cb(message, origin)` for every App instead of only the reference ★ |
| `addSceneView({mode, title, closable, open})` | The one **2D map** (`mode: 'map'`) or **3D map** (`'3d'`) tab of a ws without built-in views; it draws the header targets with the robot table. Always has the 2D · 3D tools strip |
| `setMapSource(source)` · `mapSource()` · `addSceneControl(element, mode)` · `setViewAppExtra(fn)` | The floor map of the multi-robot views, the bottom-right box (`mode` `'3d'` = the point-size row of the 3D view instead, shown without robots too), and a note with its tone per robot row (see above) |
| `sendGoal(name, goal, { app, feedback, timeoutMs })` → `Promise<{accepted, goal_id, error, result}>` | A goal of an action, to the reference ★ or `app`. `feedback` is called with the progress. `result` is a promise: it resolves when the goal is done and is rejected with the reason when it failed, or was refused. When the connection is lost the `name` of the error is `Disconnected`: the robot may still be doing it. It can be left alone |
| `cancelGoal(name, request, { app })` · `cancelGoalToTargets(name, request)` | Cancel, at one App · at every target (answers as `callServiceToTargets`) |
| `getParameters(node, names)`, `setParameters(node, params)`, `describeParameters(node, names)` | `params/get` · `params/set` · `params/describe` |
| `publishTwistToTargets(topic, linear, angular, lateral = 0, vertical = 0, to?)`, `publishJointState(topic, names, positions)` | Publish from the browser. `publishTwistToTargets` goes to every header target (`to` = a list of tags overrides, e.g. stop-all; `pak:base` reaches only that node, [how to write it](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/peer-network.md#choosing-apps-and-nodes)) |
| `addHint(text)` | Adds a text to the help line at the bottom left of the 2D and 3D views (e.g. `WASD teleop`) |
| `topicInfo(name)` | `{name, kind, qos, source, subscribed}` as the gateway knows it |
| `publishString(topic, text, { moves }?)` | Publish a `std_msgs/String` (up to 65,535 bytes) |
| `publish(topic, kind, payload, { moves }?)`, `Writer` | Publish a binary message (`Writer` builds the payload; kind = `net_protocol` Kind) |
| `bufferedAmount()` | Bytes that have not left this browser yet, `Infinity` without a connection. A stream of large messages (a camera) leaves some out when they pile up |
| `plugin(name)` · `plugins()` · `requirePlugin(name, why)` · `controlPanel()` | The other plugins on the page, and the element that holds the tabs on the right |
| `robotPose()`, `lookup(target, source)`, `frameTransform(frame)`, `frameTransform3d(frame)`, `transformPoint(t, x, y)`, `yawOf(q)`, `tfFrames()` | Poses from the TF buffer `{x, y, z, yaw}` (`frameTransform`: frame → map, or odom; `frameTransform3d`: the same with roll and pitch, `{r: 3×3, t: [x, y, z]}`) |
| `urdfPrimitives(filter, visual)`, `urdfMeshItems(filter, visual)`, `urdfBoxes(filter)`, `urdfLinkFrames()`, `urdfLinkTransform(name)`, `urdfJointAxes()`, `urdfArmOrigin()`, `urdfWorkspace(pitch, q1)`, `armPoints()`, `isArmLink(name)`, `mat4Apply(m, p)` | URDF information |
| `urdfTransforms(positions?)` | Link → 4×4 transform from the root of the URDF, now or for these joint values (`Map` of joint → rad or m; a joint left out is 0). |
| `urdfVisuals(transforms?)` · `urdfPosedLinks(path)` | What the robot looks like: `[{name, transform, triangles, color}]` for every `<visual>` (mesh, or its shape), base_link frame — draw it with `draw.mesh3d`, or in a plugin's own canvas with `drawParts(context2d, items, { camera, width, height }, { frame, color, alpha })` from `../mesh3d.js`. `transforms` = `Map(link → 4x4)` draws only those links there; `urdfPosedLinks(moveit_arm)` gives the links of the planned arm pose |
| `draw.arrow2d`, `draw.grid2d(msgOrTopic, builder, alpha)`, `draw.grid3d`, `draw.box3d`, `draw.primitive3d`, `draw.mesh3d` | Drawing helpers for `draw2d` / `draw3d` |
| `fitMap()`, `toast(text, ms, ok)`, `settings` | Fit the view to the displays' `bounds()`, notification (red for a failure, green when `ok` is true), settings object of the displays |
| `setArmTorque(on)`, `stopArm()`, `resetArm(target)`, `beep(freq, dur)` | Arm and buzzer RPCs (`arm/*`, `buzzer` — work only in projects that register those RPCs) |

Inside `draw3d`, `info.app` is the tag of the App being drawn and `info.drawPoints(points)` draws large point sets on the GPU (WebGL) with `points = {key, xyz: Float32Array, color: Uint8Array, channels: 3|4, count, frame: {x, y, z, yaw}, size: [k, min, max], solid}`. `key` is unique per plugin buffer; point size is `clamp(k / depth, min, max)` px; points after the first `solid` ones are drawn as soft translucent haze. It returns `false` when WebGL is unavailable, so the plugin must then draw with Canvas 2D.

More fields of `points`: `style: 'Boxes'` (default `'Points'`, the words of RViz's PointCloud2 display) fills each cell with a shaded cube and `boxSize` is its edge in m (0 = automatic: the smallest cell that leaves no gaps, because `PointCloud2` does not carry one). `style: 'Voxels'` draws the same cells with a thin rim around each one that is wider than 3 px on the screen; `minPoints` (both styles, default 1) keeps only cells with at least that many points. Points only tell which cells are occupied: a cell that is not drawn may be empty or never seen. With boxes or voxels the call returns `{size}`, the edge that was used. Cells are built in a Web Worker (`src/web/front/src/draw/point_boxes.ts`) when the arrays change, points are shown until the first ones are ready; only faces without a neighbour are kept, and above 3 million faces the cells are doubled. Pass new arrays only for a new message.

A plugin tab with its own canvas and camera calls the same renderer: `import { drawPoints, decodeCloud } from '../points3d.js'`, then `drawPoints(context2d, points, {camera: {yaw, pitch, distance, tx, ty, tz}, width, height})`. `decodeCloud(message)` turns a `PointCloud2` into `[points, points marked as loaded]`, `cloudReader(message)` gives the arrays to read each point from. An overlay draws the points of a camera that moves with `drawCloudAt(info, key, message, host.frameTransform3d(message.header.frame))` in its `draw3d`.

Meshes (`srf_msgs/Mesh`, kind 24: only the blocks that changed) work the same way: `import { BlockMesh, drawMesh } from '../mesh3d.js'`, `mesh.apply(message)` in the `subscribe` callback, then `drawMesh(context2d, mesh, info, { frame, live, loaded })`; `false` = no WebGL, draw the points instead and say so. After subscribing call `mesh.waitWhole()`, ask the publisher for the whole mesh (`host.callService('map/get_mesh', { topic })`, the answer is the decoded message and reaches only this browser) and give it to `mesh.applyWhole(answer)`: messages that arrive meanwhile are kept and applied when they are newer than the answer. `apply` and `applyWhole` return `false` when a message was lost (its `seq` skipped): ask again. Subscribe with `qos: 'keep_all'` and only while the mesh is shown — without subscribers the publisher does not build it. `mesh.fill(diameter)` closes the holes that are left up to this diameter (m, `0` = as received) in a Web Worker (`src/web/front/src/draw/hole_fill.ts`) and draws them with the mesh; call it as often as you like, `mesh.holes` is the number closed (`null` while it works). The rule is the reconstruction node's: the ball around the hole is smaller than the diameter, least area, at most 1000 edges. About 7 % of the triangles it adds lie on the back of a face that is already there (measured on two maps).

`<srf-viz-topic-picker>` (`components/TopicPicker.ts`) is one panel row that chooses a topic (RViz's Topic field): `const picker = document.createElement('srf-viz-topic-picker'); picker.start(host, { label, type: 'sensor_msgs/Imu', kind: 5, topic: 'imu/data', key: 'iphone.imu', qos, onMessage, onChange, allOrigins, watch }); body.append(picker)`, then `picker.topic`, `available`, `choose(name)`, `ready()`. The list holds the topics of that type the reference robot publishes; any name can be typed. The choice is kept in the address (`topic.<key>`) and wins over the default `topic`; a topic nobody publishes now says so. `onMessage` always gets the chosen topic; `listening: false` with `picker.listen(true / false)` receives it only while it is needed (large topics); with `qos: 'latched'` the topic becomes `on_demand`.

`<srf-viz-touch-pad>` (`components/TouchPad.ts`) is an area pressed with a mouse or several fingers: `pad.size = { width, height }` (the units of x and y and its shape; without it as large as its place, in CSS pixels), `pad.press = (touch) => …`, `pad.show(touch)` draws the points, `pad.lift()` takes the fingers away.

Gaussian splats (`PointCloud2` with the columns of a 3DGS `.ply`): `import { SplatCloud, drawSplats } from '../splats3d.js'`, `cloud.apply(message)`, then while drawing `if (cloud.ready()) drawSplats(context2d, cloud, info, { frame })`. Needs WebGL 2 (`cloud.failed`).

`<srf-viz-time-chart>` draws live lines, several cells on one time axis, for a tab: `const chart = document.createElement('srf-viz-time-chart'); parent.append(chart)`; put `chart.controls` (10 · 30 · 60 s, pause) into the tab's toolbar; `const cell = chart.cell({ title, unit, lines: [{ name: 'x' }, { name: 'y' }, { name: 'z' }], gap, minRange, floor, wrap, digits, optional })` (a line without a `color` gets the color of its axis: red, green, blue); `cell.push(message.header.stamp, [x, y, z])`; `chart.notice(text)` says in the middle why there is nothing; `chart.clear()` when another robot is chosen. The last 60 s are kept, lines are reduced to the least and the greatest value per pixel column, and nothing is drawn while the tab is hidden. `<srf-viz-attitude>` draws a box with its x · y · z axes: set its `box = [0.5, 1, 0.07]`, append it, `set({ x, y, z, w })`.

`util.js` provides `element`, `row`, `button`, `buttonRow`, `input`, `select`, `setLevel`, `number`, `numberDialog` and `parseFields` for building panels quickly, and `pointStyle(parent, name, styles)`: the `Style` · `Size (m)` controls (`Voxels`: `Size` 2 · 5 · 10 · 20 cm and `Min points`) for `drawPoints`, kept in the address under `name` (`disable(style, reason)` greys one out). `drawDepth(canvas, image)` draws a `16UC1` image (also `16UC1;zlib`), 0.2 m blue to 3 m red; it is async.

### Building a project gateway

To add plugins, topics or RPCs, the project owns its own main (same shape as `srf_viz_web`'s `main.cpp`):

```cpp
#include "srf_engine/app.hpp"
#include "srf_engine/app_config.hpp"
#include "srf_map_web_plugins.hpp"
#include "srf_nav_web_plugins.hpp"
#include "srf_teleop_web_plugins.hpp"
#include "srf_viz/web/viz_web.hpp"
#include "srf_viz/web/viz_web_cli.hpp"

int main(int argc, char** argv) {
  srf_viz::web::VizWebOptions options;
  bool help = false;
  std::string error;
  if (!srf_viz::web::parse_viz_web_options(argc, argv, options, help, error)) return 1;
  if (help) return 0;
  options.overlay_root = MY_APP_DIR "/artifacts/viz/web";  // my_app.js, built from viz/web/front/*.ts. Looked in first, before plugin folders and the core www
  options.forward_topics.push_back({"battery_status", srf_engine::net::Kind::String, srf_engine::QOS_LATCHED});

  srf_viz::web::VizWebPluginRegistry registry;
  srf_map::viz::register_web_plugins(registry, {"map", "maps"});          // srf-map (link srf_map::viz_web)
  srf_nav::viz::register_web_plugins(registry, {"slam", "navigation"});   // srf-nav (link srf_nav::viz_web)
  srf_teleop::viz::register_web_plugins(registry, {"teleop"});            // srf-teleop (link srf_teleop::viz_web)
  srf_viz::web::register_web_plugins(registry, {"diagnostics", "apps"});
  srf_map::viz::register_web_plugins(registry, {"markers"});              // srf-map (link srf_map::viz_web)
  registry.add("battery", "Battery", "/my_app.js");

  srf_engine::net::PeerNetworkOptions network;
  network.name = "my_viz_web";
  network.secret_key = options.secret_key;
  network.add_server(options.robot_host, options.robot_port, options.server_public_key);
  (options.config.empty() ? srf_engine::AppConfig() : srf_engine::AppConfig::load(options.config)).add_tool_network(network, false, options.security);  // security, secret_key_file, clients, servers, apps
  srf_engine::App app(nullptr, network);
  srf_viz::web::VizWeb web(std::move(options), std::move(registry), app.context());
  web.rpc().add_service("battery/reset", [&](const srf_engine::Json& params) {
    return srf_engine::Json::object();          // my RPC
  });
  if (!web.initialize(error)) return 1;
  return web.run();
}
```

The panels of an app are made like those of a library ([above](#the-panels-of-a-library-in-typescript)): sources in `viz/web/front/`, one file in `artifacts/viz/web/`. In CMake an app gives its folder: `srf_viz_web_library(my_viz_web "${CMAKE_CURRENT_SOURCE_DIR}")`.

```bash
cmake -S srf-viz -B build -DSRF_VIZ_WEB_PROJECT_DIR=/path/to/my-ws/viz/web   # the CMakeLists.txt in that folder builds the app
```

```cmake
add_executable(my_viz_web main.cpp)
target_link_libraries(my_viz_web PRIVATE srf_viz::web)
```

### What a plugin may rely on, and what the page refuses

- Pages are sent with `Content-Security-Policy: script-src 'self'`: only `.js` files that this gateway serves run. A `<script>` or `onclick="…"` inside HTML text, `eval` and `new Function` do not run, so text from outside (an App name, a topic name) cannot become a program. Use `addEventListener` and `textContent`. A Worker may also come from a `blob:`.
- `tests/web/host_names.json` holds the names of the host object. A test in a real Chrome (`srf_viz_web_host` in `ctest`, skipped without Chrome) fails when one goes away. After adding one: `node tests/web/test_host.mjs <srf_viz_web> --write`.
- `tests/web/play_page.mjs` is for the test of a library or an app: its built file in a real Chrome where only the host is played, so what each press sends can be counted without a viewer and without a robot ([srf-map](https://github.com/dooboostore-robotics/srf-map/blob/main/viz/tests/test_web.mjs) uses it).
- Before and after changing the page itself, with a recording: `tests/web/inventory.mjs` lists every text, tooltip and button in all views and tabs (English, Korean, wide, phone) and names those that are gone; `tests/web/speed.mjs` measures the first picture and the 3D frames.
- The page is made in `src/web/front`: `src/` (TypeScript, SWC elements and `index.html`) and `assets/` (`style.css`, `pin.html`, `vendor/`) → `build.sh` → `artifacts/web/`, which is committed and is the only folder the viewer serves. Building the web viewer with CMake runs `build.sh` by itself when the sources changed, if Node, `pnpm` and the packages checkout are there. `src/web/front/build.sh --watch` builds again at every save (reload the page to see it; types are checked only by `build.sh` and CMake). Without them (a robot) the committed `dist/` is served as it is; `ctest` (`srf_viz_web_built`) fails when it is not from these sources. After merging two branches, build again instead of merging `dist`. The modules that plugins import keep their address (`/swc.js`, `/i18n.js`, `/mesh3d.js`, `/plugins/util.js`, …).

## Caveats and limits

- **Plain HTTP, unless you start it with [`--https`](#https)**: the PIN and the session cookie travel unencrypted. Someone who can listen in on the same network (open Wi-Fi, a shared switch) can read them and drive the robot until the viewer restarts. On networks you do not trust use `--https`, or keep the default `--bind 127.0.0.1` and use an SSH tunnel.
- **Do not forward the port from this PC** (reverse proxy, `ssh -R` / `ssh -g`, `socat`, a tunnel service): what such a program passes on arrives from this PC itself, and with `Host: localhost` or `127.0.0.1` it is not asked for the PIN. nginx sends exactly that by default, so everyone who reaches the proxy gets in. A proxy that keeps its own domain name as `Host` is refused, and so is one that speaks HTTPS in front of a viewer that runs over HTTP: use `--https` instead.
- The PIN protects the web page only. The peer port (`--peer-port`) and the robots' own ports are protected by keys only with `network.security: true`: then list who may attach in `network.clients` (`--config` for the peer port). Security is off by default, and then anyone on the network can attach.
- The `teleop` plugin (srf-teleop) publishes on `cmd_vel_teleop` (twist_mux teleop priority). In apps without twist_mux (e.g. the simulator demo) the robot will not move.
- Topics without a supported kind (types with no codec) cannot be forwarded. Also, the browser (`decodeFrame` in `app.js`) **decodes only built-in kinds** — user types (64–255) reach the gateway but arrive at plugins as `null`. The easiest way to ship your own data is a String (JSON) topic.
- srf-nav's Navigation panel reads parameters of the `global_costmap`/`local_costmap` nodes, so without a navigation stack it shows an error message (first image above).

## Related documents

- [viz overview — Qt / Web / TUI comparison](../README.md)
- [Peer network](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/peer-network.md) — how the gateway connects to the robot, keys
- [Engine concepts](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/README.md) — topics, services, actions, QoS
- [Simulator (srf-simulator)](https://github.com/dooboostore-robotics/srf-simulator#readme) — a demo to view in the web viewer

## Source locations

- [`src/web/main.cpp`](../src/web/main.cpp) — `srf_viz_web`
- [`include/srf_viz/web/`](../include/srf_viz/web/) — `viz_web.hpp` (VizWeb, VizWebOptions), `viz_web_cli.hpp`, `viz_web_plugins.hpp`, `context_link.hpp`, `web_rpc.hpp`, `http_server.hpp`, `web_auth.hpp` (PIN, sessions, Host / Origin checks), `websocket.hpp`
- [`src/web/`](../src/web/) — implementation (`viz_web.cpp` default topic list, `web_rpc.cpp` default RPCs, `http_server.cpp` the addresses, `channel/` the three sockets, caching and thinning)
- [`src/web/front/src/`](../src/web/front/src/) — `index.html` and `index.ts` (where the page starts: services, the app on `<body>`, its elements), `swc.ts` (`/swc.js`, SWC for the page and the plugins), `VizAppBody.ts` (the app: holds the language, brings the plugins, opens the connection), `repositories/` (what comes from outside: the gateway, the address, texts, meshes, plugin files), `services/` (what the page knows and does with it), `models/` (`App`, `AppState`, `TfTree`, `Urdf`, `Plugin` …), `messages/` (the binary messages), `plugin/` (the host that a plugin gets: `HostTopics`, `HostTargets`, `HostViews`, `HostScene` and `HostRobot` take the services they need, `HostPage` puts them together, `PluginHost` adds what is of one plugin: topics on its name, panels in its tab), `pages/` (`index.ts`: the one page, only the query changes), `components/`, `styles/GlobalStyle.ts` (of the texts of `t('key')`, which stand on the page in every language, it shows one), `types/` (`window.d.ts`, `SrfViz.Host`: what every plugin gets; a plugin adds its own with `&`), `utils/` (small functions), `draw/` (WebGL), `plugins/` (`apps.ts`, `diagnostics.ts`: the plugins that ship with the viewer), `plugin-parts/` (not plugins: the parts that plugins share, served as `/plugins/util.js` …). [`assets/`](../src/web/front/assets/) — `style.css`, `vendor/`, `pin.html` (the only file served before login)
- [`net_protocol.hpp`](https://github.com/dooboostore-robotics/srf-engine/blob/main/include/srf_engine/net/net_protocol.hpp) (srf-engine) — frame types and kind numbers
