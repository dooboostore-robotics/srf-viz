[English](README.md) · 한국어

# srf-viz — SRF 뷰어

**로봇이 보는 것을, 나도 본다.** 같은 로봇을 세 곳에서 본다: 브라우저, 데스크톱 창, SSH로 붙은 터미널(글자). [소개 페이지](https://dooboostore-robotics.github.io/viz).

![웹 뷰어에서 로봇이 둘러볼수록 방의 3D 지도가 채워진다](docs/images/front/hero.gif)

*로봇이 지도를 만드는 동안 웹 뷰어가 바로 그린다. 시뮬레이션.*

| 브라우저에서 | 데스크톱에서 | SSH로 |
|---|---|---|
| <img src="docs/images/front/web.jpg" width="250" alt="웹 뷰어의 방 3D 지도"> | <img src="docs/images/front/qt.jpg" width="250" alt="Qt 뷰어의 3D 지도, 구역, costmap"> | <img src="docs/images/front/tui.jpg" width="250" alt="글자로 그린 지도와 라이다"> |
| 2D · 3D 지도, 카메라, 조종을 한 페이지에서 본다. 로봇 하나든 여럿이든 된다. 보는 기기에는 아무것도 깔지 않는다. | Qt 뷰어는 지도, costmap, 구역, 로봇 모델, 3D 화면, 로그를 창 하나에 보여 준다. | 터미널 뷰어는 지도와 라이다를 글자로 그린다. 화면이 없는 로봇 안에서 바로 쓴다. |

## 해 보기: 로봇이 달리는 것을 본다

뷰어 옆에 시뮬레이터를 받아 로봇을 하나 켜고, 두 곳에서 본다:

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

창과 터미널에 같은 로봇, 지도, 라이다가 나온다. 터미널에서 `?`는 키 목록, `q`는 끝내기다.

먼저 [준비물](#1-준비물)을 깐다. 브라우저로 보려면 [웹 뷰어](#웹-뷰어)를 본다: 이 저장소의 프로그램만으로는 토픽, 앱, 빈 격자가 나온다. 지도와 주행 패널은 다른 라이브러리의 플러그인이 더하고, [srf-examples](https://github.com/dooboostore-robotics/srf-examples/blob/main/README_KO.md)가 그렇게 쓴다.

## 무엇이 들어 있나

[SRF](https://github.com/dooboostore-robotics/srf/blob/main/README_KO.md) 로봇용 뷰어 세 가지: **Qt** 데스크톱 뷰어(3D 와 2D 지도), SSH 로도 쓸 수 있는 **터미널** 뷰어, `:8080` 으로 어떤 브라우저에든 띄워 주는 **웹** 뷰어. 셋 다 srf 의 [PeerNetwork](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/peer-network_KO.md) 로 로봇(또는 시뮬레이터)에 붙어서, 로봇이 publish 하는 것만 그린다 — TF, URDF, 지도, costmap, scan, 경로, 로그. 모든 패널과 탭은 plugin 이다.

![시뮬레이터(왼쪽, ground truth)와 Qt 뷰어(오른쪽, 로봇이 publish 한 토픽)](docs/images/vnc.png)

## 흐름

```mermaid
flowchart LR
    R["로봇<br/>srf-engine 앱"] <-->|"토픽 · 서비스"| Q["Qt 뷰어"]
    R <-->|"토픽 · 서비스"| T["터미널 뷰어"]
    R <-->|"토픽 · 서비스"| G["웹 게이트웨이<br/>srf_viz_web"]
    G <-->|"WebSocket"| B["브라우저"]
    P["플러그인<br/>패널 · 탭"] -.-> Q
    P -.-> T
    P -.-> G
```

셋이 나눠 쓰는 것, 스레드, 토픽 하나와 명령 하나가 처음부터 끝까지 가는 길: [architecture](docs/architecture_KO.md) (영어).

## 시작하기

블록을 순서대로 복사해 실행한다. 모두 macOS 와 깨끗한 Ubuntu 24.04, 26.04 머신에서 적힌 그대로 돌려 봤다.

### 1. 준비물

CMake 3.25 이상, C++20 컴파일러, git, zlib · zstd · libsodium(srf-engine 용). 웹 뷰어와 터미널 뷰어는 그 밖에 필요한 게 없고, [HTTPS](docs/web_KO.md#https)를 쓰려면 OpenSSL 3이 있어야 한다(없으면 웹 뷰어는 HTTP만 된다). Qt 뷰어는 Qt 6.4 이상이 필요하고, 없으면 건너뛴다.

**macOS** — Xcode Command Line Tools(컴파일러, git, zlib)와 [Homebrew](https://brew.sh):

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

테스트한 환경: macOS 에서 Apple Clang 21(Xcode 27) + CMake 3.28, GCC 13 + CMake 3.28(Ubuntu 24.04), GCC 15 + CMake 4.2(Ubuntu 26.04). Qt 는 6.9(Homebrew), 6.4(Ubuntu 24.04), 6.10(Ubuntu 26.04).

### 2. 소스 받기

```bash
git clone https://github.com/dooboostore-robotics/srf-viz.git && cd srf-viz
```

### 3. Configure

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

srf-viz 는 [srf-engine](https://github.com/dooboostore-robotics/srf-engine) 이 필요하다. 이 repo 옆에 checkout 이 있으면(`../srf-engine`, 또는 `-DSRF_ENGINE_DIR=/path`) 그걸 쓰고, 없으면 첫 configure 때 GitHub 에서 받아 온다(`-DSRF_ENGINE_GIT_TAG=main`). [srf-tf](https://github.com/dooboostore-robotics/srf-tf)(TF 버퍼와 broadcaster)도 같은 방식이다(`../srf-tf`, `-DSRF_TF_DIR=`). 터미널 뷰어용 [FTXUI](https://github.com/ArthurSonzogni/FTXUI) 6.1.9 도 바로 그 버전이 설치돼 있지 않으면 내려받으므로, 첫 configure 에는 네트워크가 필요하다. Qt 가 없으면 `srf-viz: Qt6 not found — skipping the Qt viewer` 를 출력하고 나머지를 빌드한다. 빌드를 빠르게 하려면 `-G Ninja` 를 붙인다(`brew install ninja` / `sudo apt install ninja-build`).

| 옵션 | 기본값 | 빌드 대상 |
|---|---|---|
| `SRF_BUILD_VIZ` | ON | Qt 뷰어 → `build/qt/srf_viz_qt` (Qt6 를 못 찾으면 메시지를 내고 건너뜀) |
| `SRF_BUILD_VIZ_WEB` | ON | 웹 뷰어 → `build/web/srf_viz_web` |
| `SRF_BUILD_VIZ_TUI` | ON | 터미널 뷰어 → `build/tui/srf_viz_tui` |

### 4. 빌드

```bash
cmake --build build -j 4
```

### 5. 테스트

```bash
ctest --test-dir build --output-on-failure
```

`100% tests passed` 가 나와야 한다: `srf_viz_core_tests`, `srf_viz_qt_tests`, `srf_viz_web_tests`(HTTP, WebSocket, JSON RPC), `srf_viz_tui_tests`(터미널 화면), 그리고 웹 페이지의 계산을 보는 `srf_viz_*_js` 아홉. Qt 가 없으면 Qt 시험이, `node` 가 없으면 그 아홉이 빠진다.

### 6. 실행해 보기

```bash
./build/web/srf_viz_web --port 8080
```

`[viz-web] http://localhost:8080/  (server 127.0.0.1:9000)` 이 출력된다. 브라우저에서 <http://localhost:8080/> 을 열면 패널과 빈 grid 가 있는 뷰어 페이지가 뜬다 — `127.0.0.1:9000` (기본값, 아직 거기서 돌고 있는 건 없다)의 App 을 기다리는 상태다. Ctrl-C 로 멈춘다. 로봇을 보려면 peer 연결을 받는 로봇을 띄우고 `--server HOST:PORT` 로 뷰어가 그쪽을 보게 한다 — 예를 들어 [srf-simulator](https://github.com/dooboostore-robotics/srf-simulator/blob/main/README_KO.md#시작하기) 데모:

```
./build/srf_simulator --port 9000                             # in srf-simulator
./build/web/srf_viz_web --server 127.0.0.1:9000 --port 8080      # here
```

터미널 뷰어도 같은 방식으로 붙고(`./build/tui/srf_viz_tui --server 127.0.0.1:9000`, `q` 로 종료), Qt 뷰어도 빌드했다면 마찬가지다(`./build/qt/srf_viz_qt --server 127.0.0.1:9000`).

### 7. 내 프로젝트에서 쓰기

프로젝트는 자기 뷰어 앱 — `main` 과 자기 패널 — 을 srf-viz 빌드 안에서 만든다([프로젝트 플러그인](#프로젝트-플러그인) 참고). CMake 의 FetchContent 로 웹 뷰어 라이브러리를 내 gateway 에 링크하는 예:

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

또는 `libs/` 아래 git submodule 로([srf-examples](https://github.com/dooboostore-robotics/srf-examples) 가 쓰는 방식), engine 을 먼저:

```bash
git submodule add https://github.com/dooboostore-robotics/srf-engine.git libs/srf-engine
git submodule add https://github.com/dooboostore-robotics/srf-viz.git libs/srf-viz
```

```cmake
add_subdirectory(libs/srf-engine)
add_subdirectory(libs/srf-viz)
target_link_libraries(my_viewer PRIVATE srf_viz::web)   # srf_viz::qt + srf_viz::qt_plugins (Qt) · srf_viz::tui + srf_viz::features_tui (terminal)
```

`GIT_TAG main` 은 최신 commit 을 따라간다. 빌드를 재현 가능하게 하려면 commit hash 로 고정한다.

### 8. 문제 해결

- **`srf-viz: Qt6 not found — skipping the Qt viewer`** — Qt 를 설치하고(`brew install qt` / `sudo apt install qt6-base-dev`) 다시 configure 한다. Homebrew 가 아닌 CMake 를 쓰면 Qt 위치를 알려 준다: `-DCMAKE_PREFIX_PATH="$(brew --prefix qt)"`.
- **첫 configure 가 `srf_engine` 이나 `ftxui` 에서 멈추거나 실패한다** — GitHub 에서 clone 하는 중이다. 네트워크/proxy 를 확인하거나, srf-engine checkout 을 이 repo 옆에 둔다(`git clone https://github.com/dooboostore-robotics/srf-engine.git ../srf-engine`).
- **`web: cannot use this address and port (another program has it?): 127.0.0.1:8080` (주소와 포트를 쓸 수 없다) 로 종료된다** — 8080 포트를 이미 누가 쓰고 있다. `--port 8081` 을 쓴다.
- **`--server` 를 줬는데 페이지가 뜨고 계속 비어 있다** — App 이 그 주소에서 listen 하고 있지 않거나(서버 포트가 필요하다, 예: 시뮬레이터의 `--port 9000`), 목록에 있는 App 만 받는다(`--secret-key-file`, `--server-public-key`. 어느 키를 거절했는지는 로봇의 로그에 있다).
- **`CMake 3.25 or higher is required`** — [Kitware 의 APT 저장소](https://apt.kitware.com/)나 `pip install cmake` 로 더 새 CMake 를 설치한다.
- **빌드 중에 머신이 극도로 느려지거나 컴파일러가 kill 된다** — 기본 Makefile generator 에서 숫자 없는 `-j` 는 모든 컴파일 작업을 한꺼번에 시작한다. 그래서 여기 빌드 명령은 `-j 4` 로 적었다. 코어와 RAM 이 더 있으면 숫자를 올리거나(작업당 약 1 GB), 알아서 적당한 수를 고르는 `-G Ninja` 로 configure 한다.

## Qt 뷰어

데스크톱 뷰어(Qt6 Widgets): TF, URDF mesh, map/costmap, scan, 경로, 로그, plugin 패널(`diagnostics`, `apps` — 기본 목록; [srf-teleop](https://github.com/dooboostore-robotics/srf-teleop) 의 `teleop`, [srf-system-agent](https://github.com/dooboostore-robotics/srf-system-agent) 의 `resources`, [srf-nav](https://github.com/dooboostore-robotics/srf-nav/blob/main/README_KO.md#뷰어-플러그인) 의 `slam` 과 `navigation`, [srf-manipulation](https://github.com/dooboostore-robotics/srf-manipulation/blob/main/README_KO.md#뷰어-플러그인) 의 `moveit` 과 `manipulator`), remote 모드.

```bash
./build/qt/srf_viz_qt --server 127.0.0.1:9000     # attach to an App; --plugins a,b,… · --tab 2d|3d|moveit
```

그 밖에: `--lang en|ko`(없으면 오른쪽 위 `EN`/`KO` 칸에서 고른 것, 그것도 없으면 시스템 언어. 칸에서 바꾸면 떠 있는 창이 바로 바뀐다), `--fixed-frame F`(`odom`), `--no-plugins`, `--distance M`(3D 카메라), `--screenshot FILE` 과 `--duration SECONDS`(그 시간 뒤에 창을 저장하고 끝낸다), `--peer-port PORT`. 모르는 옵션은 오류다.

| 입력 | 동작 |
|---|---|
| `F` | 로봇 따라가기 (높이도) |
| `C` 나 `R` | 전체 보기 카메라 |
| `Delete` | 지나온 길 지우기 |
| `[` / `]` | 왼쪽 / 오른쪽 패널 접기 · 펼치기 |
| 목표 도구: 끌기 · 표식 끌기(`Shift` / `Ctrl`) · `Esc` · `Enter` | 로봇의 지금 높이에 3D 목표를 놓고 방향 지정 · 옮기기(높이 / 방향) · 끌기 그만두기 · 보내기 |
| 드래그 · 휠 | 회전 · 이동 · 확대/축소 |

![multi-control-ws 시뮬레이터에 붙은 Qt 뷰어: 지도, costmap, 구역·마커, 로봇 모델, SLAM 패널](docs/images/qt.jpg)

costmap 표시를 켜면 `<global|local>_costmap/costmap_voxels`(`PointCloud2`)도 그린다: 장애물 점은 자홍 껍질, 팽창은 옅은 안개(CPU 로 그리며 깊이 정렬 없음). HUD 에 로봇의 `x y z yaw` 가 나온다. 목표 표식을 받아 보내는 것은 내비게이션 패널(srf-nav)이다.

패널: [docs/qt-plugins.md](docs/qt-plugins_KO.md).

## 웹 뷰어

```bash
./build/srf_simulator --port 9000 &   # srf-simulator (or any robot) accepting peer connections on 9000
./build/web/srf_viz_web --server 127.0.0.1:9000 --port 8080
# browser: http://localhost:8080/
```

기본은 이 PC 에서만 열린다. 휴대폰이나 다른 PC 에서 보려면 `--bind 0.0.0.0` 을 더하고, 터미널에 나온 주소를 열어 PIN 6 자리를 넣는다 (켤 때마다 바뀐다). 암호화하지 않는 HTTP 라 같은 망에서 엿들을 수 있다. `--https` 로 켜면 암호화하고, 화면이 휴대폰의 카메라와 센서도 쓸 수 있다 — [docs/web.md](docs/web_KO.md#https).

![웹 뷰어 2D: 구역·마커가 있는 저장된 지도, 로봇, 경로, scan, teleop 패널](docs/images/web-2d.jpg)

![웹 뷰어 3D: 같은 로봇의 URDF mesh, TF, 지도 점](docs/images/web-3d.jpg)

**로봇 여러 대를 한 뷰어에서**: `이름#id` 꼬리표가 붙은 로봇마다 상태를 따로 들고, 패널은 고른 로봇을 따라가며, **2D 지도 / 3D 지도** 화면은 모든 로봇을 지도 하나 위에 그린다. 왼쪽 아래 로봇 표에서 로봇마다 TF · Scan · Points · 모델 · Plan · Local · Trail · 마커를 따로 켜고 끈다 — [docs/web.md](docs/web_KO.md#로봇-여러-대-2d-지도--3d-지도), [multi-control-ws](https://github.com/dooboostore-robotics/srf-examples/tree/main/examples/multi-control-ws).

![웹 뷰어: 지도 하나 위의 두 로봇과 로봇별 표시 표](docs/images/multi-robot-2d.png)

웹의 3D 점(지도, 3D 지도 표면, 포인트 클라우드)은 WebGL(GPU)로 그리고, WebGL 이 없으면 Canvas 2D 로 그린다. 3D 지도는 칸을 채운 상자, voxel, 면으로도 볼 수 있다 (`Style`: `Points` · `Boxes` · `Voxels` · `Mesh`, `Size`, `Min points`). 로봇을 모는 것 (패널과 W/A/S/D 키) 은 [srf-teleop](https://github.com/dooboostore-robotics/srf-teleop) 의 `teleop` plugin 이고, 여기의 단독 뷰어에는 없다.

작은 C++ gateway(Qt 없음)가 페이지를 서비스하고, 토픽·명령·JSON RPC 를 WebSocket 으로 중계한다. 모든 패널은 JS plugin(라이브러리의 `viz/web/front/*.ts` 를 파일 하나로 지은 것, 또는 보통 `.js`)이고 C++ 쪽 짝인 `srf_viz::web::VizWebPlugin` 이 있다. 이 클래스의 `configure()` 가 패널에 필요한 토픽, RPC, static 폴더를 추가한다 — Qt plugin, 터미널 plugin 과 같은 구조다. 자세한 내용: [docs/web.md](docs/web_KO.md#c-쪽--vizwebplugin).

코어 페이지는 격자만 그린다. 지도 위 레이어는 데이터를 가진 라이브러리의 표시 플러그인이다 — `map` (srf-map), costmap · 경로 · 목표 (srf-nav `navigation`), `tf` 와 로봇 모델 (srf-tf), `odometry` (srf-localization), 레이저 scan (lds03-srf). 그래서 `srf_viz_web` 만 띄우면 로봇에 붙어도 빈 격자이고, 프로젝트 게이트웨이가 필요한 플러그인을 등록한다 ([recycling-ws/viz/web/main.cpp](https://github.com/dooboostore-robotics/srf-examples/blob/main/examples/recycling-ws/viz/web/main.cpp) 참고).

## 터미널 뷰어 (SSH 로도 동작)

```bash
./build/tui/srf_viz_tui --server 127.0.0.1:9000      # ? keys · q to quit
```

모든 기능은 plugin 이다: `map`, `topics`, `log`, `diagnostics`, `apps`. 라이브러리 기능 (텔레옵 · 주행 · SLAM · TF · odom · 마커 · 자원 · 장치) 은 각 라이브러리의 `viz/tui` 에서 온다. `?` 로 지금 화면의 키를 본다. [FTXUI](https://github.com/ArthurSonzogni/FTXUI) 로 그린다. FTXUI 6.1.9 가 설치돼 있지 않으면 configure 할 때 받아 온다. plugin 을 만들려면 [docs/tui.md](docs/tui_KO.md) 를 본다.

![터미널 뷰어: 왼쪽에 App 과 토픽, 가운데에 scan 이 얹힌 2D 지도, 오른쪽에 plugin 탭](docs/images/tui.png)

*multi-control-ws 시뮬레이터에 붙은 화면.*

### E-STOP 과 E-PAUSE (Qt · 터미널 · 웹)

단추는 오른쪽 위의 App 고르는 창에 있다. 둘 다 로봇 전체를 멈추고, 하던 일을 모두 취소하고, 사람이 풀 때까지 어떤 명령도 받지 않게 한다.

- **E-STOP** 은 토크를 모두 푼다: 팔은 떨어지고, 그리퍼는 놓고, 바퀴는 그냥 구른다. 풀면 그때의 자세로 토크가 다시 들어온다.
- **E-PAUSE** 는 토크를 쥔다: 로봇은 그 자리에 서고, 팔과 그리퍼가 쥔 것을 붙들고 있다.

정지는 하나이고 단추 둘은 그 세기다: E-PAUSE 중에 E-STOP 을 누르면 E-STOP 으로 바뀌고, E-STOP 중에 누른 E-PAUSE 는 아무것도 하지 않는다.

`hardware/e_stop_trigger` 를 `0` (E-STOP) 이나 `1` (E-PAUSE) 로 부른다. 이 서비스를 내놓는 로봇에서 된다 ([opencr-srf `EStopNode`](https://github.com/dooboostore-robotics/opencr-srf/blob/main/README_KO.md#e-stop)). 다른 App 의 줄에는 **E-STOP 없음** 이라고 보인다.

| | 웹 · Qt | 터미널 |
|---|---|---|
| 창 열기 | **대상** 단추 | `t` |
| 붙어 있는 로봇 모두 (골랐는지와 상관없이) | 줄들 아래의 **전체 E-STOP** · **전체 E-PAUSE**, 또는 `!` · `P` | `!` (창을 열지 않아도 된다) · `P` |
| 로봇 하나 | 줄 맨 끝의 **E-STOP** · **E-PAUSE**, 또는 `e` · `p` | `e` · `p` |
| 로봇마다 풀기 | 칠해진 단추를 1초 누르고 있기, 또는 `r` | `r` |

칠해진 단추가 걸린 것이다. 짧게 누르면 이미 걸려 있어도 언제나 멈춤이다: 급하게 누른 것이 팔에 토크를 돌려주는 일은 없다.

어느 로봇을 대상으로 골랐는지는 상관없고, 눌러도 고른 것은 바뀌지 않는다. 로봇 하나를 누르면 그 App 에만 (id 로) 간다. 누른 뒤 10초 안에 그 로봇의 App 이 다시 켜지면 새 것도 멈춘다. "전체 E-STOP" 은 10초 안에 켜지는 로봇도 모두 멈춘다. Qt 와 터미널은 이름마다 한 줄이라서, 이름이 같은 로봇이 둘이면 그 줄의 단추가 둘 다 멈춘다.

- 보이는 상태는 로봇이 알린 것이다. 눌렀다고 걸린 것으로 치지 않는다. 소식이 끊긴 로봇은 마지막 상태와 함께 **모름** 으로 보이고, 눌렀는데 답이 없으면 전원 스위치로 끄라고 알린다. 이 단추는 소프트웨어라서 네트워크가 있어야 한다.
- 로봇이 goal 을 끝내는 중이거나 움직이게 하는 명령이 아직 들어오면 (붙들고 있는 슬라이더 · 조종간, 다른 프로그램) 풀기를 거절한다. 무엇 때문인지 그 줄에 적힌다: 손을 떼고 2초 뒤에 다시 푼다.
- 상태는 이 창에만 보인다. 터미널에서 `!` 를 누르면 이 창이 열려 로봇의 답이 보인다.
- E-STOP 은 있지만 이 뷰어가 붙어 있지 않은 로봇은 **모름**, 막 붙은 앱은 **아직 모름** 이고 단추가 흐리다. E-STOP 이 없는 앱은 없다고 적힌다.
- 패널의 "팔 멈추기" 와 "주행 멈추기" 는 그 움직임만 멈추고 아무것도 잠그지 않는다.

### 진단 패널 (Qt · 터미널 · 웹)

![웹 뷰어 진단 패널: 전체 상태와 모든 노드](docs/images/web-diagnostics.jpg)

세 뷰어 모두 `diagnostics` 패널이 있다. `diagnostics_toplevel_state`(전체 수준)와 `diagnostics_agg` 의 status 를 묶어서 보여 준다 — [diagnostic_aggregator](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/nodes/diagnostic_aggregator_KO.md) 가 돌 때. 없으면 `diagnostics` 를 직접 모아 이름별 최신 값을 쓰고, 15 초 동안 갱신이 없으면 STALE 로 표시한다. 항목을 열면 값이 나온다. 노드(`node/<name>`)면 무엇을 publish·subscribe·제공·호출하는지, 액션, 파라미터 값이다. 관련 코드는 [src/qt/plugins/diagnostics](src/qt/plugins/diagnostics) (모델 `diagnostics_view.hpp` 도 여기), [src/web/plugins/diagnostics](src/web/plugins/diagnostics), [src/web/front/src/plugins/diagnostics.ts](src/web/front/src/plugins/diagnostics.ts), [src/tui/plugins/diagnostics](src/tui/plugins/diagnostics) 에 있다. `register_web_plugins` · `register_qt_plugins` 에 `diagnostics` 를 넘기면 켜진다.

### Apps 패널 (Qt · 터미널 · 웹)

`srf/apps` 를 내는 App 마다(srf app 은 2 초마다 자기 소개를 한다) 카드 하나가 생긴다: 이름, id, 포트, 붙는 곳, 마지막 수신, 연결마다 왕복 지연, rate, 큐, 버림, 1 분 추이, 그리고 이 viz 와의 시계 차이(어긋나면 빨강 — [clock-sync](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/clock-sync_KO.md)). 안 들리는 App 은 흐려지다 사라진다. App 을 고르면 그 App 이 내는 토픽 · 구독 · 제공하는 서비스가 보인다. 여러 App 이 같이 내는 토픽이나 주인이 둘인 서비스에는 `!` 가 붙는다(같은 App 을 두 번 띄운 실수). viz 자신도 App 으로 나온다. 관련 코드는 [src/qt/plugins/apps](src/qt/plugins/apps) (모델 `apps_view.hpp` 도 여기), [src/web/plugins/apps](src/web/plugins/apps), [src/web/front/src/plugins/apps.ts](src/web/front/src/plugins/apps.ts), [src/tui/plugins/apps](src/tui/plugins/apps) 에 있다. 패널은 Qt 뷰어, 웹 뷰어, 터미널 뷰어의 기본 plugin 목록에 들어 있다.

토픽을 열면 (웹 · Qt · 터미널) `ros2 topic info -v` 와 같은 내용이 나온다: 모든 App 의 발행자 · 구독자와 그 노드 · 클래스 · QoS, 구독자마다 그 App 이 받은 수 · 버린 수 (큐 넘침 / 늦음) · 마지막 메시지의 나이 · deadline 어김. `?` 는 그 App 이 알려 주지 않았거나 답하지 않았다는 뜻이다. 토픽을 열어 둔 동안만 묻는다.

## 프로젝트 플러그인

프로젝트는 자기 뷰어 앱 — `main` 과 자기 plugin — 을 자기 폴더에 두고 srf-viz 가 그 폴더를 가리키게 한다. 그 폴더의 `CMakeLists.txt` 가 빌드에 추가되고 core target 을 링크한다.

| 뷰어 | CMake 변수 | 링크 |
|---|---|---|
| Qt | `SRF_VIZ_PROJECT_DIR` | `srf_viz::qt`, `srf_viz::qt_plugins` |
| 웹 | `SRF_VIZ_WEB_PROJECT_DIR` | `srf_viz::web` |
| 터미널 | `SRF_VIZ_TUI_PROJECT_DIR` | `srf_viz::tui`, `srf_viz::features_tui` |

```bash
cmake -S srf-viz -B build -DSRF_VIZ_WEB_PROJECT_DIR=/path/to/my-ws/viz/web
```

예제: [docs/web.md › 프로젝트 gateway 만들기](docs/web_KO.md#프로젝트-게이트웨이-만들기) · [docs/tui.md › 프로젝트 앱에 추가하기](docs/tui_KO.md#프로젝트-앱에-더하기).

## 로봇 mesh

Qt · 웹 뷰어는 `package://<package>/<path>` 로 주어진 URDF mesh 를 viz App 의 표 (`Context::Options::packages` — App 이 자기 app.yaml 을 `srf_engine::AppConfig::load(path).packages()` 로 읽어 넣는다) 에서 `packages[<package>]/<path>` 로 찾는다. 웹 뷰어는 `GET /package/<package>/<path>` 로 받고, 패키지 폴더 밖으로 나가는 경로는 거절한다. 환경 변수는 보지 않는다.

2D 지도, 3D, MoveIt 화면이 같은 것을 그린다: `<visual>` 마다 그 mesh(binary STL, 또는 COLLADA `.dae` 를 재질의 색까지), 아니면 상자 / 원기둥 / 공(`qt/robot_model.hpp`, 웹: `host.urdfVisuals()`, `src/web/front/src/draw/urdf_mesh.ts`). 색은 URDF 의 `<material>` 색이고, 없으면 link 이름으로 정한 색(바퀴, 라이다, 카메라, 몸)이며 조금 밝게 한다. 다른 종류이거나 읽지 못한 mesh 는 그 link 의 collision 모양으로(없으면 3 cm 상자) 바꿔 그리고, 어느 파일이 왜 안 됐는지 한 줄로 알린다: Qt 는 화면 아래, 웹은 화면 위이고 웹은 누르면 다시 받는다. 3D 와 MoveIt 화면은 mesh 를 그대로 그린다(많으면 2 mm 격자로 줄인다: WebGL 로 그리는 웹은 삼각형 20,000 개, CPU 로 그리는 Qt 는 2,000 개가 넘을 때). 2D 지도와 WebGL 이 없는 브라우저는 성긴 것을 쓴다: 12 mm 격자, 작은 부품은 삼각형 900 개를 넘지 않는 만큼 더 촘촘히(3 mm 까지). collision 모양은 Collision 단추를 켰을 때만 나온다.

## 구성

```
include/srf_viz/qt/     Qt viewer public headers (srf_viz::qt, srf_viz::qt_plugins)
include/srf_viz/web/    web viewer gateway headers (srf_viz::web)
include/srf_viz/tui/    terminal viewer headers (srf_viz::tui; default plugins → srf_viz::features_tui)
src/qt/  src/web/  src/tui/      implementation and the stand-alone viewer executables (main.cpp); built-in panels in src/{qt,web,tui}/plugins/<name>/
src/web/front/          web viewer page: src/ (TypeScript, index.html) + assets/ (style.css, pin.html, vendor/) → build.sh → artifacts/web/, what the viewer serves
tests/                  unit tests
docs/                   architecture.md · tui-design.md · qt-plugins.md · web.md · tui.md · images/
```

## 문서

| 문서 | 내용 |
|---|---|
| [짜임](docs/architecture_KO.md) | 뷰어 셋이 나뉘는 모양 · 나눠 쓰는 것 · plugin 이 끼는 곳 · 스레드 (영어) |
| [웹 뷰어](docs/web_KO.md) | 사용법 · 화면 · core plugin · WebSocket 프레임 · JSON RPC · JS plugin 과 host API · 프로젝트 gateway |
| [Qt 뷰어 plugin](docs/qt-plugins_KO.md) | core 패널 · plugin registry · 패널 만들기 |
| [터미널 뷰어 (TUI)](docs/tui_KO.md) | 기본 plugin · plugin 만들기 · 프로젝트 앱 ([설계](docs/tui-design_KO.md)) |

## 라이선스

[MIT](LICENSE)
