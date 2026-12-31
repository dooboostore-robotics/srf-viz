[English](architecture.md) · 한국어

# 구조

> **요약**: 뷰어 셋(웹, Qt, 터미널)이 저마다 하나의 SRF App으로 로봇에 붙어 토픽을 구독하고 서비스를 부른다. 계산은 `srf_viz::core`를 함께 쓰고, 패널은 모두 플러그인에서 온다. 쓰는 법: [웹](web_KO.md), [Qt 플러그인](qt-plugins_KO.md), [터미널](tui_KO.md). 터미널 뷰어의 속 짜임: [tui-design](tui-design_KO.md).

## 부품

```mermaid
flowchart LR
    R["srf-engine<br/>로봇의<br/>토픽과 서비스"]
    subgraph W["웹"]
        G["게이트웨이<br/>srf_viz::web"] <-->|"HTTP, /ws/topic · service · action"| B["브라우저의 페이지<br/>src/web/front/src/index.ts"]
    end
    R <--> G
    R <--> Q["Qt 뷰어<br/>srf_viz::qt"]
    R <--> T["터미널 뷰어<br/>srf_viz::tui"]
    C["srf_viz::core<br/>화면도 Qt도 없음"]
    G -.->|쓴다| C
    Q -.->|쓴다| C
    T -.->|쓴다| C
```

| 부품 | 코드 | 하는 일 |
|---|---|---|
| core | `include/srf_viz/core`, `src/core` | 화면과 상관없는 것: 저장소, 명령, 지도 계산, 메뉴와 창의 규칙, 모델, 3D와 그래프 계산 |
| 웹 게이트웨이 | `src/web`: `VizWeb`, `ContextLink`, `HttpServer`, `WebRpc` | 페이지를 내주고, 토픽을 WebSocket 프레임으로(거꾸로도), JSON RPC를 서비스 호출로 바꾼다. 그리지는 않는다 |
| 웹 페이지 | `src/web/front/src` | 로봇마다 값을 갖고, 2D · 3D를 그리고, 플러그인에 `host` API를 준다 |
| Qt 뷰어 | `src/qt`: `Viz`, `VizWindow`, `VizModel`, `MapView2D`, `SceneView`; `src/qt/window`: `VizWindow`가 짜 맞추는 조각 (`SidePanes`, `ViewTabs`, `SceneViews`, `ControlPanel`, …); `src/qt/scene`과 `src/qt/map`: 3D 장면과 2D 지도. `SceneView`와 `MapView2D`가 그리는 층(`layers/`)과 마우스 도구(`tools/`)의 차례를 정한다; `src/qt/drawing`: 둘이 같이 쓰는 것 | `VizModel`이 core의 store, App들, App마다의 TF(`AppFrames`), 토픽 표(`app_topics/`), 하나로 합친 진단(`MergedDiagnostics`)을 갖고, 화면들이 거기서 읽어 그린다 |
| 터미널 뷰어 | `src/tui`: `App`, `Window`, `Page` | core의 저장소와 모델이 가진 것을 FTXUI로 그린다 |
| 패널 | `src/{qt,web,tui}/plugins/<name>`, `src/web/front/src/plugins/<name>.ts` | srf-viz에 딸려 오는 패널 |

### 셋이 함께 쓰는 것

| 뷰어 | `srf_viz::core`에서 쓰는 것 |
|---|---|
| 터미널 | 거의 전부: `Store`, `services/`(`TopicService`, `ServiceService`, `ActionService`), `Robots`, `map/`, `presentation/`, `models/` |
| Qt | 터미널과 같이 `Store` (마지막 값), `Robots` (붙은 App, 대상, 기준 ★)와 `DriveChannel` (주행 명령은 대상에게, 빠진 것은 세운다). 그 밖에 몇 가지: `block_mesh`, `fill_choice`, `point_boxes`, `time_chart`, `worker`, `models/topics`, `models/apps/{app_card,app_clock}`. srf-map의 3D 지도 패널은 `splats`와 `hole_fill`도. |
| 웹 게이트웨이 | `models/topics` (토픽의 자세한 정보와 카운터), `services/goal_watch` (목표가 끝났는지) |
| 웹 페이지 | C++은 없다. 같은 계산이 JavaScript로 한 번 더 있다: `point_boxes.js`, `hole_fill.js`, `mesh3d.js`, `splats3d.js`, `plugins/fill_choice.js`, 그래프(`models/TimeChartModel.ts`) |

### 플러그인이 끼는 자리

플러그인은 뷰어마다 C++ 클래스 하나다. App의 `main`이 원하는 것을 그 뷰어의 등록부에 넣고, 뷰어가 시작할 때 만든다.

```mermaid
flowchart LR
    M["App의 main"] -->|"add(id, factory)"| REG["플러그인 등록부"]
    REG --> W["웹<br/>configure(VizWebHost)"]
    REG --> Q["Qt<br/>initialize(VizHost)"]
    REG --> T["터미널<br/>install(App)"]
    W --> JS["브라우저의 JS 모듈<br/>default[name](host, entry)"]
```

| 뷰어 | 바탕 클래스 | 더할 수 있는 것 | 딸려 오는 것 |
|---|---|---|---|
| 웹 | `srf_viz::web::VizWebPlugin` | 넘겨줄 토픽, RPC 메서드, 정적 파일 폴더. JS 쪽은 패널, 화면, 겹쳐 그리기, 지도 도구 | `diagnostics`, `apps` |
| Qt | `srf_viz::qt::VizPlugin` | dock, 탭, 2D와 3D 화면 위에 겹쳐 그리기 | `diagnostics`, `apps` |
| 터미널 | `srf_viz::tui::Plugin` | 페이지, 주 메뉴 줄, 상태 칸, 지도 층 | `map`, `topics`, `log`, `diagnostics`, `apps` |

다른 라이브러리의 패널(주행, 내비게이션, 지도, 팔 …)은 그 라이브러리의 `viz/`에 있고 같은 방법으로 더한다.

## 스레드

토픽 콜백은 srf-engine의 스레드에서 돈다. 어느 뷰어도 거기서 그리지 않는다.

| 뷰어 | 자기 스레드 | 값이 화면까지 가는 길 |
|---|---|---|
| 웹 게이트웨이 | 연결을 받는 것 하나, 연결마다 읽는 것 하나, 브라우저마다 쓰는 것 하나, RPC용 둘(하나는 느린 호출용), 0.25초마다 로봇 연결을 보는 것 하나 | 콜백이 메시지를 인코딩해 브라우저마다의 큐에 넣는다 |
| Qt | Qt 스레드, `run_in_background`가 잠깐 쓰는 것 | 콜백이 자물쇠를 잡고 `shared_ptr`를 바꿔 끼우고, Qt 스레드가 33 ms 타이머로 다시 그린다 |
| 터미널 | 화면 스레드, 호출과 목표를 보내는 작업 스레드 둘, 취소를 보내는 것 둘, 목표가 끝났는지 되묻는 것 하나(목표가 있을 때만) | 콜백이 `TopicSlot`을 채우고, 화면 스레드가 0.1초마다, 그리고 키를 누를 때마다 읽는다 |

패널은 `run_in_background`(Qt)나 `ServiceService` · `ActionService`(터미널)로 서비스 호출을 화면 스레드 밖에서 하고, 답은 화면 스레드로 돌아온다. `run_in_background`는 부른 때의 기준 App(★)에게 묻는다. 창을 닫으면 기다리던 호출을 깨워 끝낸 다음 플러그인을 지운다.

## 흐름

웹 뷰어의 토픽 하나와 명령 하나:

```mermaid
sequenceDiagram
    participant R as 로봇
    participant G as 게이트웨이
    participant B as 브라우저
    R->>G: 토픽 메시지
    Note over G: 인코딩해서 브라우저마다의<br/>큐에 넣는다
    G->>B: 프레임 (kFrameTopic)
    B->>G: JSON RPC {id, method, params}
    G->>R: 서비스 호출
    alt 서비스가 답한다
        R-->>G: 응답
        G-->>B: {id, ok: true, result}
    else 실패했거나 모르는 method
        G-->>B: {id, ok: false, error}
    else 10초 안에 아무것도 없다
        Note over B: promise가 거절된다
    end
    opt 로봇이 사라진다
        G->>B: {type: robot, connected: false}
        Note over G: 갖고 있던 latched 값을 잊는다
    end
```

- **느린 브라우저**가 다른 브라우저를 늦추지 않는다: 저마다 메시지 256개짜리 큐가 있다. 차면 큰 메시지부터, 그다음 오래된 것부터 버린다. latched와 `keep_all` 토픽은 더 오래 남긴다. 부르기의 JSON 답과 액션의 끝은 버리지 않는다(액션의 진행은 버릴 수 있다): 그것이 4096개 쌓이도록 받지 않는 브라우저는 끊고, 화면은 다시 붙는다.
- **늦게 붙은 브라우저**는 모든 latched 토픽의 마지막 값을 바로 받는다.
- **게이트웨이가 사라지면** 페이지가 1초마다 다시 시도한다.

## 메시지

이 저장소는 토픽, 서비스, 액션을 새로 정의하지 않는다. [srf-engine](https://github.com/dooboostore-robotics/srf-engine)(`srf_engine/msgs.hpp`)의 메시지를 쓴다. 게이트웨이와 브라우저 사이의 프레임과 JSON은 [web.md](web_KO.md#websocket-프레임)에 있다.
