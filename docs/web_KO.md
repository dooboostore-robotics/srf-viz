[English](web.md) · 한국어

# 웹 뷰어 (web/)

> **한 줄로**: 로봇에 붙어 HTTP로 페이지를 내주고 토픽 · 명령 · RPC를 WebSocket으로 잇는 작은 C++ 게이트웨이(`srf_viz_web`)다. 아무것도 깔지 않고 **브라우저만으로** 지도, 3D, scan, URDF를 보고, 목표를 주고, 몰고, 지도 마커와 일정을 고친다. 패널은 모두 JS 플러그인이다.

![웹 뷰어 — 지도, scan, 플러그인 패널](images/web.png)

*시뮬레이터 데모(`srf_simulator --port 9310`)에 붙은 웹 뷰어. 왼쪽: Topics(실제 Hz), 가운데: 지도 + scan + TF, 오른쪽: 플러그인 탭.*

## 언제 쓰나

- 노트북, 태블릿, 휴대폰에서 아무것도 깔지 않고 로봇을 볼 때 (같은 네트워크에서, `--bind 0.0.0.0`과 PIN으로: [다른 기기에서 열기](#다른-기기에서-열기))
- 여러 사람이 같은 로봇을 한꺼번에 볼 때 (브라우저 여럿 → 게이트웨이 하나 → 로봇 연결 하나)
- 지도 마커와 구역, 일정처럼 **고치는 화면**이 필요할 때
- 프로젝트만의 패널을 JS 파일 하나로 더하고 싶을 때

데스크톱의 성능이나 MoveIt 같은 패널이 필요하면 [Qt 뷰어](../README_KO.md#qt-뷰어)를, SSH 터미널뿐이면 [TUI](tui_KO.md)를 쓴다. 견준 표는 [viz 개요](../README_KO.md)에 있다.

## 그림

```mermaid
flowchart LR
  subgraph BROWSER["브라우저 (하나 이상)"]
    APP["app.js<br/>지도 · 3D · Topics"]
    PLG["plugins/*.js<br/>diagnostics · apps<br/>(+ 라이브러리 / 프로젝트 패널)"]
    PLG -- "host API" --> APP
  end
  subgraph GW["srf_viz_web (게이트웨이)"]
    HTTP["HttpServer<br/>페이지, plugins.json, 정적 파일,<br/>패키지 메시, WebSocket 셋"]
    LINK["ContextLink<br/>토픽 ↔ 프레임"]
    RPC["WebRpc<br/>JSON RPC, 작업 스레드 둘"]
    CTX(("Context<br/>+ PeerNetwork"))
    HTTP --- LINK --- CTX
    HTTP --- RPC --- CTX
  end
  ROBOT["로봇 SRF 앱<br/>(--port 9000)"]
  APP <-- "바이너리: kFrameTopic(1) ↓ / kFramePublish(2) ↑" --> HTTP
  APP <-- "글: JSON RPC · 이벤트 · 로봇 상태" --> HTTP
  CTX <-- "PeerNetwork (TCP)<br/>토픽 구독 · 서비스 · 액션" --> ROBOT
```

## 쓰는 법

```bash
cmake --build build --target srf_viz_web -j 4
./build/web/srf_viz_web --server 192.168.0.10:9000            # → http://localhost:8080/
./build/web/srf_viz_web --server 127.0.0.1:9310 --port 8110 --bind 0.0.0.0   # phones and other PCs too, with the PIN
```

| 옵션 | 기본값 | 뜻 |
|---|---|---|
| `--server HOST[:PORT]` | `127.0.0.1:9000` | 붙을 App (포트가 없거나 잘못되면 9000) |
| `--secret-key-file FILE` | — | 이 게이트웨이의 비밀 열쇠 ([만드는 법](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/peer-network_KO.md#열쇠-app마다-한-쌍)). 보안을 켠 로봇에 필요하다 |
| `--security on\|off` | — | 아래의 모든 것을 이긴다. 이것이 없으면, 붙기만 하는 뷰어는 명령줄로 열쇠를 받았을 때 켜고, 아니면 `--config`의 `network.security`를 따르고, 그것도 없으면 파일에 보안 칸이 하나라도 있을 때 켜고 없으면 끈다. `--peer-port`로 포트를 열 때는 `network.security`를 따르고, 안 적었으면 끈다. 그때 열쇠나 보안 칸(`secret_key_file`, `clients` 등)을 주고 보안을 말하지 않으면 오류다 |
| `--server-public-key KEY` | — | 그 App 의 공개 열쇠 (`mC4v…8Xs=`) |
| `--config APP_YAML` | — | `network` 칸이 있는 app.yaml: `secret_key_file`, `servers`, `apps`, 그리고 `clients`에 `--peer-port`로 붙을 수 있는 App들 |
| `--port PORT` | `8080` | 웹 서버 포트 (1–65535) |
| `--bind ADDRESS` | `127.0.0.1` | 들을 IPv4 주소. 기본은 이 PC뿐이다. `0.0.0.0`이면 다른 기기에도 열리고, 그 기기는 PIN을 넣어야 한다 |
| `--https FOLDER` | — (HTTP) | 이 폴더의 인증서로 HTTPS로만 연다 ([HTTPS](#https)) |
| `--make-certificate FOLDER` | | 그 폴더를 한 번 만들고 끝난다. `--name 이름이나_IP`(여러 번 가능)는 인증서에 이름이나 주소를 더한다 |
| `--www DIR` | 소스 트리의 `artifacts/web/` | 정적 파일 폴더 (설치했으면 `share/srf/viz-web`) |
| `--peer-port PORT` | `0` (끔) | 다른 srf 앱(예: object-detector)이 이 게이트웨이를 거쳐 붙는 peer 포트. 로봇 연결을 하나 더 만들지 않고 로봇의 토픽, 서비스, 액션에 닿는다 |
| `--lang en\|ko` | 시스템 언어 | 터미널에 찍는 글의 언어 (`LC_ALL`, `LC_MESSAGES`, `LANG`. 한국어가 아니면 영어) |
| `-h`, `--help` | | 사용법 |

모르는 인자는 오류다. `srf` 명령과 달리 환경 변수 `SRF_SERVER`을 읽지 않는다.

### 언어

화면은 영어나 한국어로 나온다. 주소의 `?lang=en` · `?lang=ko`가 먼저이고, 없으면 브라우저의 언어를 따른다. 오른쪽 위의 `EN`/`KO` 고르는 칸으로 바꾸면 새로고침 없이 바로 바뀌고 (PIN 화면에도 있다), 고른 것은 주소에 남는다. 모든 언어의 글은 프로그램 안에 들어 있으니(`artifacts/lang/*.yaml`, `/lang.json`으로 내준다. 화면은 언어 목록도 거기서 안다), 새로 받으면 뷰어를 다시 빌드하고 다시 켠다. `--lang`은 게이트웨이의 터미널에만 쓴다. 브라우저 두 개가 서로 다른 언어로 볼 수 있다.

### 다른 기기에서 열기

```bash
./build/web/srf_viz_web --server 192.168.0.10:9000 --bind 0.0.0.0
```

터미널에 열 주소와 무작위 6자리 PIN이 나온다. PIN은 시작할 때마다 새로 만든다. 다른 기기의 브라우저에는 PIN 화면이 먼저 나오고, 맞게 넣으면 뷰어가 다시 시작할 때까지 들어온 채로 있다(다시 시작하면 PIN 화면이 저절로 다시 나온다).

- PIN은 stdout이 아니라 터미널 자체(`/dev/tty`)에 쓴다: 파일로 돌린 로그, 토픽, `rosout`, 웹 응답 어디에도 남지 않는다. 터미널 없이 시작했으면(서비스, `-t` 없는 `ssh host command`) 보여 주지 않고, 이 PC에서만 뷰어를 열 수 있다.
- 이 PC(`http://localhost:PORT`, `http://127.0.0.1:PORT`)에는 PIN을 묻지 않는다. SSH 터널(`ssh -L 8080:localhost:8080 pc`)도 이 PC로 친다: 터널을 가진 사람은 어차피 PC에 들어올 수 있고, 터널은 암호화되어 있다.
- 틀린 PIN: 한 주소에서 5번, 또는 모든 주소를 합쳐 20번을 넘으면 그다음부터 1, 2, 4 …초를 기다린다(주소마다 많아야 5분, 전체로는 1분). 그래서 넘겨짚기는 1,000,000가지 가운데 하루 약 1,440번이다. 이미 들어온 세션과 이 PC는 기다리지 않는다. 계속 넘겨짚는 사람이 다른 기기의 *새* 로그인을 막을 수는 있다. 그때는 이 PC를 쓴다. 터미널에 넘겨짚는 주소가 나온다.
- 모든 요청(정적 파일, `/plugins.json`, `/package`, WebSocket)을 `HttpServer::admit` 한 곳에서 검사한다. `Host`는 IP 주소, `localhost`, 이 PC의 이름(`.local`을 붙인 것도) 가운데 하나여야 하고 `Origin`이 이 서버의 것(켠 방식대로 `http://`나 `https://`, 그리고 같은 호스트)이어야 한다. 그래서 브라우저에 연 다른 사이트의 페이지가 로봇에 닿지 못한다(사이트를 건너는 WebSocket, DNS rebinding).

### HTTPS

브라우저는 HTTPS(또는 `localhost`)로 연 페이지에만 카메라, 마이크, 움직임 센서, 위치를 준다. 또 HTTPS면 PIN과 나머지 모두를 같은 네트워크에서 엿들을 수 없다. 켜라고 해야만 켜진다.

```bash
./build/web/srf_viz_web --make-certificate secrets/https   # 한 번만
./build/web/srf_viz_web --server 192.168.0.10:9000 --bind 0.0.0.0 --https secrets/https
```

휴대폰은 `https://<PC 이름>.local:PORT/`로 연다: 터미널에 `authority.crt`의 SHA-256 지문과 함께 나오고(인증서에 있는 이름과 주소만 나온다), PC의 주소가 바뀌어도 그대로다. 첫 명령은 폴더를 만들고 끝난다(그 위의 폴더는 있어야 한다). 폴더가 이미 있으면 아무것도 바꾸지 않고 그렇다고 말한다.

| 파일 | |
|---|---|
| `server.key` | 비밀: 서버의 열쇠. 내 사용자만 읽는다(0600, 폴더는 0700). 복사하거나 커밋하지 않는다 |
| `server.crt` | 서버의 인증서. `localhost`, `127.0.0.1`, `::1`, 이 PC의 이름, 그 이름에 `.local`을 붙인 것, `--name`으로 준 것에 쓴다. 823일 동안 쓴다(아이폰은 825일을 넘으면 받지 않는다) |
| `authority.crt` | 휴대폰에 설치할 인증서. 공개해도 된다 |

발급자는 이 인증서 하나에만 서명하고, 발급자의 열쇠는 어디에도 쓰지 않고 버린다. 그래서 휴대폰이 이 발급자를 믿는다고 해서 다른 인증서를 만들어 속일 수 있는 사람은 없다. 발급자 인증서에는 쓸 수 있는 이름도 적혀 있다(critical name constraints).

- PIN은 HTTP일 때와 똑같이 묻는다. 세션 쿠키는 `Secure`이고 이름이 `__Host-`로 시작한다.
- 같은 포트에 평문 HTTP로 오면 `https://`로 돌려보내기만 한다: 화면도 로그인도 없다.
- 뷰어의 페이지는 IP 주소, `localhost`, 이 PC의 이름으로만 열린다. `--name`으로 준 다른 이름은 인증서에는 들어가지만 `Host` 검사가 여전히 거절한다.
- `.local`에는 mDNS가 있어야 한다: PC가 답하고(macOS는 그대로, Ubuntu는 `avahi-daemon`) 네트워크가 통과시켜야 한다(사무실이나 손님용 네트워크는 막는 곳이 있다). 안 되는 곳에서는 IP 주소로 연다: `--make-certificate secrets/https-ip --name 192.168.0.5`로 인증서에 주소를 넣고, 주소가 바뀌면 새 폴더를 만든다. 새 폴더에는 새 `authority.crt`가 있으니 휴대폰에 그것을 설치하고 옛것은 지운다.
- 폴더는 뷰어가 웹으로 내주는 폴더(화면, 플러그인, 패키지) 밖에 있어야 한다. 안에 있으면 뷰어가 켜지지 않는다.
- 연결 하나가 악수와 요청에 쓸 수 있는 시간은 모두 합쳐 5초다. 로그인 전의 연결은 64개까지 기다리고, 하나 더 오면 가장 많이 기다리는 주소의 가장 오래된 것을 끊는다. 이 PC의 것은 다른 주소의 것이 없을 때만 끊는다. 이미 열린 화면은 세지 않는다.
- 뷰어를 빌드할 때 OpenSSL 3이 있어야 한다(Ubuntu의 `libssl-dev`). 없으면 HTTP만 되는 뷰어로 빌드되고, `--https`는 오류로 끝난다.

**아이폰에 한 번 설치하기.** 애플의 인증서 설치 차례를 따른 것이고, **진짜 아이폰에서는 아직 안 해 봤다**.

1. `authority.crt`를 휴대폰으로 옮긴다. 확실한 길은 파일을 직접 보내는 것이다(AirDrop, 메일). 아니면 Safari로 `https://<PC 이름>.local:PORT/certificate`를 연다. 로그인 전에도 된다. Safari가 아직 모르는 사이트라고 경고하면 세부사항을 보고 그래도 방문한다.
2. 내려받았으면 설치하기 전에 휴대폰에 나온 SHA-256 지문을 뷰어의 터미널에 나온 것(`--make-certificate`가 찍은 것과 같다)과 견주고, 다르면 설치하지 않는다: 네트워크를 쥔 사람이 다른 인증서를 건넸을 수 있다. 휴대폰에서 보는 곳은 웹의 안내 글들에 따르면 설정 → 프로파일이 다운로드됨 → 더 많은 세부사항 → 인증서 → 지문이다. 애플의 문서에는 그 화면 설명이 없고, 우리도 직접 보지 못했다. PC에서 다시 보려면 `openssl x509 -in secrets/https/authority.crt -noout -fingerprint -sha256`.
3. 설정 → 일반 → VPN 및 기기 관리 → 내려받은 프로파일 "srf-viz …" → 설치.
4. 설정 → 일반 → 정보 → 인증서 신뢰 설정 → "srf-viz …"를 켠다.
5. Safari로 `https://<PC 이름>.local:PORT/`를 열고 PIN을 넣는다. 이제 경고가 없어야 한다.

되돌리려면 VPN 및 기기 관리에서 프로파일을 지운다.

### 화면

| 자리 | 내용 |
|---|---|
| 위 줄 | WebSocket 상태 (붙은 로봇 App이 없으면 로봇 연결 상태), 그리고 오른쪽 끝 ◨ 옆의 **대상 고르기** "대상 [★ robot1#9b9993 +1 ▾]" (아래 *대상* 참고). `Fit`과 **따라가기 (F)** 는 2D · 3D 도구 줄에 있고, 커서 좌표는 "★ robot x y z yaw" 옆의 지도 정보 줄에 있다 |
| 가운데: 그리는 것 | 각 창에서 켜고 끈다: 2D · 3D 창 위 도구 줄과 창 안의 App 표. Grid (core) + 표시 플러그인이 더하는 것: Map (srf-map), Global/Local costmap · Plan · Local plan (srf-nav), Robot model · URDF visual/collision · TF axes · Axes · Joint axes (srf-tf), Odom · Odometry filtered · Robot trail (srf-localization), Laser scan (lds03-srf), Map zones / markers (srf-map) … 플러그인이 없으면 격자만 그린다. |
| 왼쪽: App Topics | 대상 고르기에서 고른 App마다 한 묶음, 그 App을 2D · 3D에 그릴지 정하는 네모가 있다. 이름을 누르면 접힌다. 고른 App이 떨어지면 빨간 점으로 남는다. App마다 아래에 그것이 내는 토픽: 구독 스위치(끄면 그 App에게서 그 토픽을 더 받지 않는다), 이름, Hz. 플러그인은 기다리는데 아무 App도 내지 않는 토픽은 viz 자신 아래에 `아무도 내지 않는다`으로 나온다. 이름을 누르면 자세히 나온다 (아래 그림) |
| 왼쪽: Topics | 아는 App이 없을 때, 게이트웨이의 토픽과 kind, 출처(core / 플러그인 이름), 실시간 Hz, 구독 스위치. 비면 숨는다 |
| 가운데 | `2D` / `3D` 탭 (플러그인이 탭을 더할 수 있다) |
| 오른쪽 | 플러그인 탭 |

| 입력 | 2D 지도 | 3D |
|---|---|---|
| 끌기 | 옮기기 | 왼쪽: 돌리기, 오른쪽/Shift: 옮기기 |
| 휠 | 확대 / 축소 | 확대 / 축소 |
| 누르기 | 켜져 있는 플러그인 지도 도구로 간다 (srf-nav: Navigation에서 모드를 골랐을 때 목표, 초기 위치 추정, 경유점) | — |
| `F` | 로봇 따라가기 켜고 끄기 | 〃 |
| `[` / `]` | 왼쪽 / 오른쪽 접기 · 펼치기 | 〃 |
| `PageUp` / `PageDown`, `Shift`+휠 | — | 바라보는 점을 올리기 / 내리기 |

운전 키(W/A/S/D …)는 [srf-teleop](https://github.com/dooboostore-robotics/srf-teleop)의 `teleop` 플러그인에 있다.

두 화면의 왼쪽 위에 로봇의 자세가 나온다(`map`에서 본 `base_link`의 `x y z yaw`. `map → odom`이 없으면 `odom`에서 본 것이고 그렇다고 표시한다). 높이는 TF에서 오고 roll과 pitch는 쓰지 않는다. 3D의 따라가기는 로봇의 높이도 따라간다.

### 주소에 보이는 것이 담긴다

화면에서 고른 것은 모두 query에 있다(SWC의 라우터, 플러그인은 `host.router`). 그래서 새로 고치거나 같은 링크를 다른 브라우저에서 열어도 같은 화면이 나온다. 기본값과 다른 것만 적는다. 여러 개를 고른 것은 이름을 되풀이한다: `targets=pak&targets=pa23`. query가 하나라도 있는 링크는 그대로 받아들인다: 적혀 있지 않은 것은 기본값이다. query 없는 주소는 이 브라우저가 마지막에 보던 것을 연다(`localStorage` 항목 하나, `srf.view`). 주소는 SWC의 라우터가 읽고 쓴다. 늘 `replace`이므로 뒤로 가기는 여전히 페이지를 떠난다.

| 이름 | 담는 것 |
|---|---|
| `view` · `tab` | 가운데 탭 (늘 적는다) · 오른쪽 탭 |
| `displays` | 기본과 다르게 바꾼 표시와 도구 버튼: `displays=map&displays=-grid` |
| `follow=0` · `cam3=yaw,pitch,distance,z[,x,y]` · `cam2=scale[,x,y]` | 따라가기 끔 · 3D와 2D 카메라. 따라가는 동안에는 바라보는 점을 적지 않는다 |
| `targets` | 손으로 고른 로봇들, 기준 ★이 맨 앞. 로봇 이름이 든 링크는 그 로봇들을 명령 대상으로도 고른다 |
| `off.<robot>` · `hide.<view>` | 로봇 표에서 끈 칸 (`*` = 그 로봇을 그리지 않는다) · 그 화면에서 그리지 않는 로봇 |
| `views` · `left=0` · `right=0` | 열거나 닫은 탭 · 접은 양옆 칸 |
| `topicsoff` · `topic.<key>` | 끈 토픽 (게이트웨이가 모든 브라우저에 끊는다) · 토픽 칸에서 고른 토픽 |
| `dots` · `surface` · `fill.<robot>` · `floor` · `markersoff` | 3D 점 크기 · 3D 지도 스타일과 상자 크기(`surface=Boxes&surface=0.03`), 또는 복셀 크기와 최소 점 수(`Voxels`, `0.1`, `3`) · 불러온 3D 지도에서 메울 구멍의 지름(m) · 바닥 지도 · 숨긴 마커와 구역 (srf-map) |
| `cameraoff` · `cameraoff.<app>` | 끈 카메라와 카메라 칸 (realsense-srf) |

`#id`는 시작할 때마다 바뀌므로 로봇은 이름으로 적는다. 이름이 같은 앱 둘은 항목 하나를 함께 쓴다. `fill.<robot>`은 이 화면에 그리는 것만 바꾸고 로봇이나 지도 파일은 건드리지 않는다. 아무도 읽지 않는 이름은 버리고, `token`, `pin`, `password` 같은 이름은 거절한다. 값은 링크를 만든 사람이 준 것이므로 확인해서 쓰고 절대 `innerHTML`에 넣지 않는다.

### 로봇 여러 대 (2D 지도 / 3D 지도)

App 여러 개가 한 게이트웨이에 붙으면(표시는 `name#id`) 페이지는 App마다 따로 갖고 있다: 마지막 값, TF, 표시 스위치. 모든 App은 `name#id`로 보인다(`host.appLabel`. 이름은 그 App의 네트워크 이름이고 절대 바꿔 부르지 않는다). 내장 **Apps** 탭에 모든 App이 나오고, 모든 App에(로봇 / 도구를 가르지 않는다 — viz 서버, probe, tui도 App이다) **대상** 네모와 **★ 기준** 버튼(머리 줄에서 고르는 것과 같은 상태), **2D** / **3D**(★로 만들고 지도 탭을 연다), 그리기 스위치가 있다. 다시 시작한 App의 옛 id는 새 id로 합친다. **앱 찾기**는 알림은 오지만 붙어 있지 않은 App을 보여 준다(rpc `apps/discover`, 안내에 쓸 peer 포트도 알려 준다). ws에 내장 2D/3D 화면이 없으면(`builtin_views`가 빔, 예: multi-control-ws) Apps 플러그인이 **2D 지도** 하나와 **3D 지도** 하나를 등록한다(`host.addSceneView({mode})`) — 로봇마다의 화면은 없다: 지도는 머리 줄에서 대상으로 고른 로봇들을 그린다.

**앱 추가.** 같은 고르기 창의 아래에 이 viz가 붙어 가는 앱들이 있다(`PeerNetwork::add_server` 등, rpc `app/add_server` · `app/remove_server` · `app/connect_server` · `app/disconnect_server`). **앱 추가**는 같은 네트워크에서 찾은 앱을 보여 주고 주소, 이름, 그리고 보안이 켜져 있으면 상대의 공개키를 받는다. 상대 앱의 `network.clients`에 있어야 할 이 viz의 공개키도 보여 준다. "다음에 켤 때도 붙기"는 `--config` 파일의 `network.servers`에 적는다(주석은 남는다). `--config`가 없으면 viz를 끌 때까지만이다. **빼기**는 파일에서도 빼고, **떼기**는 파일을 바꾸지 않는다. Qt viz의 대상 고르기에도 똑같이 있고, 터미널 viz에는 아직 없다.

**나에게 붙여줘.** 거꾸로, 다른 앱에게 이 viz로 붙어 오라고 부탁한다(rpc `app/ask_to_connect`, 그 앱의 서비스 `app/add_server`). 단추는 이 viz가 아는 서버마다 있고, **다른 앱에게 붙여 달라고 하기**는 네트워크에서 찾은 앱이나 적은 주소에 한다: 잠깐 붙어서 부탁하고 뗀다. 그 앱이 붙어 오면 이 viz가 붙어 가던 연결은 끊는다. 붙어 오지 못하면 까닭이 나오고 연결은 전대로다. `--peer-port`가 없으면 운영체제가 고른 포트를 모든 네트워크 인터페이스에 열고, viz를 끌 때까지 열려 있다. 방화벽이 있으면 `--peer-port`를 주고 그 포트를 연다. `network.security: true`면 양쪽이 서로의 `network.clients`에 있어야 한다. 보안을 끄면 열쇠 없이 된다: 같은 네트워크의 누구나 그런 앱에게 같은 부탁을 할 수 있고, viz가 연 포트에 붙을 수 있다. 그 앱을 다시 켤 때까지만이다. 주소는 그 앱으로 가는 길에서 이 컴퓨터가 가진 것이라 NAT를 넘지는 못한다. Qt 뷰어의 대상 고르기에도 같은 목록이 있고, 터미널 뷰어에서는 앱 탭에 있다.

**대상과 기준 (★).** 머리 줄의 고르기(브라우저의 select가 아니라 따로 만든 창)는 붙어 있는 모든 App을 이름순으로 보여 준다(로봇을 가르지 않는다): ☑ 대상 · ★ 기준 · ● 살아 있음 / ○ 사라짐 · `name#id` · rtt · 마지막으로 본 때, 그리고 모두 선택 / 모두 해제. ↑↓ · Space (고르기) · `*` / Enter (★) · Esc. 첫 대상은 페이지가 스스로 고른다: 아무것도 받지 않는 App(router)은 고르지 않고, 다른 App이 있으면 이 뷰어 자신도 고르지 않는다. 저절로 뽑혔을 뿐인 대상은 주소에 적힌 App이 붙으면 물러난다. 사람이 보기나 패널을 이미 썼거나(누르기, 휠, 키. 머리 줄 · 왼쪽 · 탭을 누른 것은 치지 않는다) 몰고 있으면 ★과 함께 그대로 남고, 나중에 붙은 주소의 App은 대상이 되지 않는다: 어디로 보낸 로봇이 취소와 멈춤을 계속 받는다. App이 붙어 있는 동안 대상은 적어도 하나, 기준은 정확히 하나이고, 기준은 늘 대상이다(고르지 않은 줄의 ★을 누르면 함께 골라진다). 고른 것은 주소에 App **이름**으로 남는다(`targets`). **모든 대상**에 가는 명령: teleop(WASD, 버튼 — `host.publishTwistToTargets`), 멈춤, 내비게이션 취소, SLAM 시작/멈춤, 지도 불러오기/내리기, 충돌 막기 켜고 끄기(`host.callServiceToTargets`). **기준에만** 가는 명령: 처음 자세, 목표, 경유점, 경로 미리보기, 지도 저장/지우기/복사, 장치 패널(`host.callService` / `host.publish`의 기본) — 대상이 여럿이면 "→ robot1(…) 에게만" 알림이 뜬다(`host.noteReferenceOnly`). 오른쪽 패널은 App을 고르는 칸 대신 "→ ★ robot1(…) +1" 한 줄로 시작한다. 지도는 기준을 따라가고, 기준의 이름표에는 ★, 다른 대상에는 굵은 테두리가 붙는다.

![2D 지도: 로봇 표, 바닥 지도, 마커](images/multi-robot-2d.png)

| 왼쪽 아래: **로봇 표** | |
|---|---|
| 줄 | **대상** 로봇 하나 (머리 줄에서 고르지 않은 로봇은 표에도 없고 그리지도 않는다). 첫 네모 "모두"가 이 화면에서 그 로봇을 통째로 켜고 끈다. ★은 기준. 플러그인이 이름 아래에 메모를 달 수 있다 (`host.setViewAppExtra` → `{note, tone}`) |
| 칸 | 로봇마다, 표시마다 네모 하나: TF (+ Axes) · Scan · Points · Model · Plan · Local · Trail · Markers (있는 표시만). 왼쪽의 App마다 스위치와 같은 값이다. 머리글 둘째 줄은 모든 로봇의 한 칸을 통째로 켜고 끈다 (`모두` = 모든 로봇) |
| 남는 곳 | "모두" 네모(화면마다, 로봇 이름으로)와 칸 모두 주소에 남는다 (`hide.<view>`, `off.<robot>`). 기본은 모든 대상을 그린다 |

| 오른쪽 아래: **바닥 지도** | |
|---|---|
| 지도 하나 | 지도가 있는 플러그인(srf-map)이 모든 로봇을 위해 바닥 지도 하나를 그린다 (`host.setMapSource`): `undefined` = 로봇마다 자기 지도, `origin` = 그 로봇의 실시간 지도, `'static'` = 가져온 지도를 `once: true`인 겹쳐 그리기가 한 번 그린다. `mapLayer: true`인 겹쳐 그리기가 이것을 따른다 |
| 공통 지도 | 로봇 둘 이상에 있는 origin · id가 같은 지도가 "공통"으로 먼저 나온다 |
| 자리 | `host.addSceneControl(element)`가 플러그인의 상자를 여기 넣는다 |

로봇 하나만 보여 주는 화면(카메라 화면 등)은 고른 것이 없으면 첫 App을 쓴다.

![3D 지도](images/multi-robot-3d.png)

## 핵심 플러그인

| id | 탭 | 하는 일 | 쓰는 토픽 / RPC |
|---|---|---|---|
| `diagnostics` | Diagnostics | 전체 상태와 `diagnostic_aggregator`가 묶은 상태. 그것이 없으면 `diagnostics`를 이름마다 모은 것. 항목을 열면 값이 나온다 ([diagnostics.ts](../src/web/front/src/plugins/diagnostics.ts)) | `diagnostics`, `diagnostics_agg`, `diagnostics_toplevel_state` |
| `apps` | Apps | `srf/apps`를 내는 App마다 카드 하나(이름, id, 포트, 왕복 시간, 속도, 큐, 버린 수, 1분 흐름, 시계 차이). 하나를 고르면 토픽, 구독, 서비스 ([apps.ts](../src/web/front/src/plugins/apps.ts)) | `srf/apps` 토픽, `apps/detail` RPC |
| `resources` | Resources | 컴퓨터 상태와 웹 터미널 — [srf-system-agent](https://github.com/dooboostore-robotics/srf-system-agent)의 `viz/web`로 옮겼다 (`srf_system_agent::viz::register_web_plugins(registry, {"resources"})`, target `srf_system_agent::viz_web`). `system/*` RPC와 `system/terminal/out` 토픽을 더한다 | |
| `teleop` · `teleop_drone` | Teleop | 방향 버튼, STOP, 속도 슬라이더, 운전 키 — [srf-teleop](https://github.com/dooboostore-robotics/srf-teleop)의 `viz/web`로 옮겼다 (`srf_teleop::viz::register_web_plugins(registry, {"teleop"})`, target `srf_teleop::viz_web`) | `cmd_vel_teleop`을 낸다 |
| `markers` | `지도 마커 · 구역` | 마커와 구역을 놓고, 그리고, 고치고, 저장한다 — [srf-map](https://github.com/dooboostore-robotics/srf-map)의 `viz/web`로 옮겼다 (`srf_map::viz::register_web_plugins(registry, {"markers"})`, target `srf_map::viz_web`). `markers/upsert`·`remove`·`save` RPC를 더한다 | |
| `scheduler` | `스케줄` | crontab처럼 정한 시각에 액션 goal을 보낸다 — [srf-scheduler](https://github.com/dooboostore-robotics/srf-scheduler)의 `viz/web`로 옮겼다 (`srf_scheduler::viz::register_web_plugins(registry, {"scheduler"})`, target `srf_scheduler::viz_web`). `scheduler/call` RPC와 `scheduler/status` 토픽을 더한다 | |

- 내비게이션 패널(`slam`, `navigation`, `mapeditor`)과 그 RPC(`nav/*`)는 [srf-nav](https://github.com/dooboostore-robotics/srf-nav/blob/main/README_KO.md#뷰어-플러그인)의 웹 플러그인이다: 프로젝트 게이트웨이가 `srf_nav::viz::register_web_plugins(registry, {"slam", "navigation"})`로 더한다. 지도 패널(`maps`: 불러오기, 저장, 삭제, 복사)과 `map/*` RPC는 [srf-map](https://github.com/dooboostore-robotics/srf-map/blob/main/README_KO.md#뷰어-플러그인)에서 온다. `navigation`은 costmap, plan, 목표, 경유점도 그리고 지도 누르기(목표, Initialpose Estimate, 경유점)를 맡는다.
- core는 격자만 그린다. 다른 지도 층은 그 데이터를 가진 라이브러리의 표시 플러그인이다(패널이 없어 탭도 없다): `map` — [srf-map](https://github.com/dooboostore-robotics/srf-map) (`srf_map::viz::register_web_plugins(registry, {"map"})`), `tf` — [srf-tf](https://github.com/dooboostore-robotics/srf-tf) (TF 축, URDF 로봇 모델), `odometry` — [srf-localization](https://github.com/dooboostore-robotics/srf-localization) (odom, filtered, 지나온 길), 라이다 scan은 lds03-srf의 `lds03` 패널.
- `srf_viz_web`은 `diagnostics, apps`를 켠다. 프로젝트 게이트웨이가 라이브러리에서 `teleop`, `map` / `markers`, `tf`, `odometry`, `scheduler` …를 더한다.
- 플러그인이 패널을 만들지 않으면 그 탭은 사라진다.

실제로 놓은 마커와 구역 (map_marker 노드가 있는 프로젝트):

![지도 마커와 구역 (웹 Viz)](images/map_markers.png)

## 짜임과 동작

### WebSocket 프레임

화면 하나는 WebSocket 셋을 쓴다: 하나로 큰 지도나 카메라가 가는 동안 다른 하나의 명령이 밀리지 않는다. 저마다 `src/web/channel/`에 클래스가 있다.

| 주소 | 클래스 | 오가는 것 |
|---|---|---|
| `/ws/topic` | `TopicChannel` | 양쪽의 토픽, `listen`, `apps`, 로봇 상태 |
| `/ws/service` | `ServiceChannel` | JSON RPC: `host.callService`, `ServiceService` |
| `/ws/action` | `ActionChannel` | `ActionService`의 JSON RPC: 목표, 취소, 진행, 결과 |

`?page=`(16진수 32자리, 붙을 때마다 새것)는 어느 셋이 한 화면인지 말한다(`WebPage`). 비밀이 아니고 이것으로 열리는 것도 없다: 소켓마다 PIN과 `Origin` 검사를 따로 거친다. 셋 가운데 하나가 끊기면 그 화면은 떠난 것이다: 기다리던 부르기는 버리고, 나머지는 많아야 1초 뒤에 닫는다. 탭이 닫힐 때 셋은 차례 없이 끊기므로 그동안은 화면이 나머지로 보낸 것을 더 읽는다. 다만 멈춤과 로봇을 움직이지 않는 토픽 메시지만 한다.

**차례.** 부르기는 저마다 그 전에 화면이 소켓마다 보낸 수를 적고(`"sent":[topic, service, action]`), 그것이 다 온 뒤에 돈다. 서비스와 액션은 한 줄에 선다: `arm/stop`(서비스)이 먼저 보낸 `moveit/execute`(액션)를 앞지르지 않는다.

**멈춤.** `WebRpc::add_stop_service`나 `add_action_cancel`로 더한 것(`e_stop/press`, `arm/stop`, `moveit/cancel`, `nav/cancel` …)은 아직 오는 중인 것을 기다리지 않는다. 멈춤보다 먼저 보냈는데 아직 하지 않은 것은 하지 않는다: 부르기는 작업 스레드의 줄에 이미 섰어도(느린 부르기 뒤의 `teleop/start`) 거절하고, 멈춤 뒤에 온 토픽 메시지는 보낸 쪽이 로봇을 움직이는 것이라고 표시했으면(`kWebMoves`) 버린다. 화면은 0이 아닌 모든 `Twist`와 모든 `JointState`에 표시한다. 다른 것은 보내는 쪽이 적는다: `host.publishString(topic, text, { moves: true })`. 0인 `Twist`에는 표시가 없고, 버려지지 않는다. `e_stop/press`는 모든 화면의 것이다: 어느 화면이든 그때까지 보낸 것을 거절하고, 막 나가고 있는 토픽 메시지도 기다리지 않는다. `add_query_service`로 더한 것(읽기, 화면이 볼 것 고르기)은 로봇을 움직이지 않으므로 거절하지 않는다.

프레임은 **바이너리**이거나 **글**이다:

| 방향 | 종류 | 내용 |
|---|---|---|
| 게이트웨이 → 브라우저 | 바이너리 `kFrameTopic = 1` | 토픽 메시지. 본문 = `[u8 type][u16 topic_len][topic][u8 kind][payload]` (PeerNetwork와 같은 `net_protocol.hpp` 정의에서 맨 앞 길이만 뺀 것) |
| 브라우저 → 게이트웨이 | 바이너리 `kFramePublish = 2` | 브라우저가 내는 것 (`cmd_vel_teleop` Twist, JointState …). 게이트웨이가 자기 Context에 내고 → PeerNetwork → 로봇. Twist는 `QOS_CMD_VEL`, String은 `QOS_KEEP_ALL`, Image는 `QOS_SENSOR_DATA`, 나머지는 `QOS_DEFAULT` |
| 게이트웨이 → 브라우저 | 바이너리 `kWebPart = 100` | 256 KiB를 넘는 메시지(또는 그 뒤에서 기다리는 같은 토픽의 더 작은 메시지)의 64 KiB 조각 하나: `[u8 100][u32 number][u32 offset][u32 total][bytes]`. 작은 토픽이 그 사이로 지나간다. `app.js`가 조각을 붙이고 토픽 콜백은 한 번 돈다. |
| 브라우저 → 게이트웨이 | 바이트 `kWebMoves = 101` | 로봇을 움직이는 `kFramePublish` 앞에 붙는다, 위의 멈춤 |
| 브라우저 → 게이트웨이 | 글 | `{"type":"listen","fresh":…,"topics":[…]}`: 이 브라우저가 지금 보여 주는 `on_demand` 토픽 |
| 브라우저 → 게이트웨이 | 글 | `{"type":"apps","names":[…]}`: 이 브라우저가 고른 대상 (App 이름). 게이트웨이는 브라우저들이 고른 App을 합쳐 그 App들에게서만 받는다. 고르지 않은 App은 `srf/apps` 와 `from_all` 토픽 (바닥 지도 고르개의 지도) 만 보낸다 |
| 게이트웨이 → 브라우저 | 글 | `{"type":"incoming","items":[{topic, origin, part}]}`: 로봇에서 오고 있는 큰 메시지. `{"type":"changed","topic","origin"}`: 이 브라우저가 듣지 않는 동안 `on_demand` 토픽이 바뀌었다 |
| 양쪽 | 글 | JSON RPC 요청과 응답, RPC 이벤트, 로봇 상태 `{"type":"robot","connected":true}` |

`kind`는 메시지 타입 번호다: Twist 1, String 2, TF 3, Scan 4, Imu 5, Odometry 6, JointState 7, Grid 8, Path 9, Diagnostics 10, Log 11, Pose 12, PoseCov 13, Empty 14, Bool 15, Rpc 16, Image 17, ParameterEvent 18, MapMarkers 19, DiagnosticStatus 20, PointCloud2 21, NavSatFix 22, CameraInfo 23, Mesh 24, ServiceEvent 25, TransitionEvent 26, Joy 27, JoyFeedback 28, BatteryState 29, Audio 30 (1–63은 SRF용, 64–255는 사용자 타입).

### 넘겨주는 토픽 (forward_topics)

시작할 때 게이트웨이는 기본 목록을 구독해서 브라우저에 넘긴다:

`tf`, `tf_static`, `robot_description`, `joint_states` (core의 TF buffer와 URDF 도우미, 패널이 함께 쓴다), `diagnostics`, `rosout`

- 플러그인은 자기가 읽는 토픽을 `configure()`에서 `host.add_topic`으로 더한다(출처 = 플러그인 이름): `map`과 `map_markers` (srf-map), costmap · `plan` · `local_plan` · `goal_status` · `slam_status`와 `map_*` / `collision_status` 문자열 (srf-nav), `odom` · `odometry/filtered` (srf-localization), `scan` (lds03-srf), `imu` (opencr-srf), `srf/apps` (apps, `apps/detail` RPC와 함께), `diagnostics_agg` · `diagnostics_toplevel_state` (diagnostics).

- 프로젝트의 main은 `VizWebOptions::forward_topics`에 `{name, kind, QoS}`를 더한다(이름이 같으면 덮어쓴다. 출처 `project`).
- 브라우저 플러그인도 실행 중에 RPC `topic/register`로 더할 수 있다(출처 = 플러그인 이름).
- **latched** QoS 토픽(지도, 상태 문자열, `tf_static` …)은 게이트웨이가 마지막 값을 갖고 있다가 **늦게 붙은 브라우저에도 바로** 보낸다(`tf_static`은 내는 쪽마다 나뉘어 오므로 64개까지 갖는다). 로봇이 끊기면 지운다.
- **`on_demand`** latched 토픽(불러온 지도의 메시와 스플랫, 수십 MB)은 듣는 브라우저에만, 저마다 한 번 간다: 스타일을 고르기 전에는 아무것도 보내지 않고, 다시 돌아와도 또 보내지 않는다. 게이트웨이는 처음 듣는 쪽이 생길 때 구독하고 그 뒤로 계속 구독하므로, 아무도 보지 않아도 바뀐 지도를 다시 받아 온다.
- 자주 오는 토픽은 보여 줄 속도로 솎는다: `joint_states` 30 Hz, `odom`·`odometry/filtered` 20 Hz, `local_plan` 10 Hz. `tf` 는 솎지 않는다: 노드마다 자기 변환을 따로 낸다. 붙은 브라우저가 없으면 프레임을 만들지도 않는다.

바이너리 payload 안의 문자열은 `u16` 길이를 쓰고, 65535바이트부터는 `0xFFFF` + `u32` 길이다(엔진의 `rpc_codec`과 같다).

### JSON RPC

드물게 오가는 명령(지도, 파라미터, 액션)은 글 프레임의 JSON RPC로 간다. 게이트웨이가 작업 스레드에서 **이 App이나 원격의 SRF 서비스 호출**로 바꾼다. 오래 걸리는 것(지도 복사, 메시지 통째로)에는 둘째 스레드가 있어 다른 명령이 기다리지 않는다. 한 줄에는 256개까지 서고, 넘으면 가장 오래된 것을 거절한다. 멈춤은 버리지 않는다. 멈춤만 서 있으면 이미 선 것과 같은 멈춤(method, App, 값)을 거절한다: 선 것이 대신한다. `add_message_service`로 더한 method의 답은 바이너리 프레임으로 온다.

```jsonc
// request (browser → gateway)
{"id": 7, "method": "params/get", "params": {"node": "planner_server", "names": ["expected_planner_frequency"]}, "sent": [12, 6, 0]}
// response
{"id": 7, "ok": true,  "result": { ... }}
{"id": 7, "ok": false, "error": "unknown method: foo"}
// 목표 (add_action으로 더한 method): 답은 받아들였는지, 그 뒤에 진행과 끝이 요청의 id로 온다
{"id": 8, "ok": true, "result": {"accepted": true, "goal_id": "…"}}
{"goal": 8, "feedback": {"distance_remaining": 3.2}}
{"goal": 8, "ok": true, "result": { ... }}
{"goal": 8, "ok": false, "error": "the goal is in a wall"}
```

| method | params | 부르는 SRF 서비스 / 액션 |
|---|---|---|
| `topic/list` | — | 게이트웨이의 토픽 목록 (`name, kind, source, subscribed, qos, stats, stats_short, attention, muted`) |
| `topic/register` | `name, kind, qos(default/sensor/latched/command/keep_all), source, subscribe, on_demand` | 브라우저에 넘길 토픽을 더한다 |
| `topic/subscribe`, `topic/unsubscribe` | `name, app` | 구독을 켜고 끈다. `app`(이름)이 있으면 그 App의 것만 넘기거나 끊는다 |
| `topic/detail` | `name` | 모든 App의 내는 쪽과 구독하는 쪽 |
| `app/info` | `app` (`name#id`, 16자리 모두) | 그 App의 `srf/apps/<id>`: 내는 것, 구독하는 것, 주는 서비스 |
| `viz/self` | — | 게이트웨이 자신의 App 이름과 id |
| `params/get` | `node, names: [...]` | `<node>/get_parameters` |
| `params/set` | `node, parameters: {name: value}` (int/double을 지키려고 지금 타입을 먼저 읽는다) | `<node>/set_parameters` |
| `params/describe` | `node, names: [...]` → `descriptors: {name: {type, read_only, description}}` (읽기 전용 파라미터는 `params/set`이 까닭과 함께 거절한다) | `<node>/describe_parameters` |
| `controller/switch` | `start: [...], stop: [...], strictness` | `controller_manager/switch_controller` |
| `rl/reload` | — | `rl_nav_controller/reload` |

플러그인은 `configure()`에서 자기 method를 더한다 — 예: srf-nav의 `nav/*`(navigate_to_pose, compute_path_to_pose, navigate_through_poses, compute_path_through_poses, cancel)와 `map/*`(load, save, delete, unload, slam_mode, image, image_put). [srf-nav](https://github.com/dooboostore-robotics/srf-nav/blob/main/README_KO.md#뷰어-플러그인) 참고.

요청에 `app`(`name#id`)을 실으면 그 App에만 간다. 노드까지 적으면(`pak:arm`) 까닭을 말하고 거절한다. 요청은 많아야 1 MiB이고, 큐 둘은 저마다 256개를 갖는다(넘치면 가장 오래된 것을 버린다). 브라우저 쪽의 기본 제한 시간은 10초다.

## 늘리기 — 플러그인

### 플러그인이 내놓는 것: `PluginDefinition`

파일의 `default`는 목록이다. `/plugins.json`의 이름마다 `SrfViz.PluginDefinition`을 돌려주는 함수 하나를 둔다(플러그인이 하나뿐이어도 같은 꼴). 페이지는 이것으로 탭을 만들고, 화면이 보일 때와 떠날 때 플러그인에게 알린다. 파일에 그 이름이 없으면 화면에 그렇다고 뜬다.

| 이름 | 뜻 |
|---|---|
| `main` | 가운데 탭: `{ title, factory, connected, disconnected }`과 `addView`의 옵션 (`id`를 안 적으면 플러그인의 이름) |
| `menu` | 오른쪽 자기 탭의 칸: 같은 넷과 `addPanel`의 옵션. 한 탭에 칸이 여럿이면 목록으로 |
| `overlays` | 2D · 3D 위에 그리는 것, `addOverlay` 참고 |
| `api` | 다른 플러그인이 쓸 것: `host.plugin(이름).api` |
| `placed()` | `main`과 `menu`가 자리를 잡은 뒤 한 번 |

```
페이지가 뜬다             함수(host, entry), 이어서 placed()
탭을 처음 연다            factory(host) → connected(host, 요소)
다른 탭으로 가거나 닫는다   disconnected(host, 요소)
탭을 다시 연다            connected(host, 요소)      factory는 한 번만
```

`factory`는 요소 자체를 돌려주므로(SWC로 만든 것, 직접 만든 custom element, 보통 요소) 페이지는 태그 이름을 모른다. 글을 돌려주면 HTML이다: `div`의 `innerHTML`이 되고 `connected`는 그 `div`를 받는다. 넣기 전에 실행되는 것(`script`, `iframe`, `on…`, `javascript:`)은 뺀다(`utils/safe_html.ts`). 버튼의 누르기는 `connected`에서 `addEventListener`로 단다. 다른 프로그램에서 온 이름이나 메시지는 그래도 `textContent`로 넣는다. 엘리먼트 이름은 라이브러리 이름으로 시작한다(`lds03-srf-panel`, `srf-viz-apps`). 이름 목록이 페이지에 하나뿐이라(`customElements`) 두 플러그인이 같은 이름을 쓰면 뒤에 온 쪽에 먼저 온 쪽의 화면이 나온다. `test_built.py`가 검사한다. 타이머와 그리기는 `connected`에서 시작해 `disconnected`에서 끝낸다. 탭이 안 보여도 들어야 하는 것(기록, 겹쳐 그리기)은 함수 안에서 바로 구독한다.

### 라이브러리의 패널, TypeScript 로

라이브러리는 웹 패널의 소스를 `viz/web/front/` (C++ 쪽은 `viz/web/`)에, 결과인 파일 **하나**를 `artifacts/viz/web/<라이브러리>.js`에 둔다(`srf-scheduler` → `srf_scheduler.js`). 결과는 저장소에 올려서 Node가 없는 로봇은 그대로 내준다. 파일에는 플러그인이 이름별로 들어 있다. 페이지는 `/plugins.json`의 이름(등록부의 id)으로 골라 `default[이름](host, entry)`를 부른다. 다 갖춘 예는 [srf-scheduler](https://github.com/dooboostore-robotics/srf-scheduler/tree/main/viz/web/front)다.

`viz/web/front/index.ts` (시작하는 곳. 파일은 옆에 얼마든지 나눠도 된다):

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

`viz/web/front/`은 저마다 하나의 `pnpm` 프로젝트다: `package.json`, `pnpm-lock.yaml`, `pnpm-workspace.yaml`, esbuild를 돌리는 `build.mjs`(다른 라이브러리에서 넷을 복사하고 이름만 바꾼다), 그리고 편집기와 타입 검사가 쓰는 `tsconfig.json`:

```json
{ "extends": "../../../../srf-viz/src/web/front/tsconfig.json", "include": [".", "../../../../srf-viz/src/web/front/src/types"] }
```

- srf-viz가 내주는 것은 import만 하고 파일에 넣지 않는다: SWC는 `@dooboostore/simple-web-component`, 부품은 `srf-viz/i18n`, `srf-viz/util`, `srf-viz/device_status` (`DeviceStatus`: 장치 하나가 `diagnostics`로 알리는 상태), `srf-viz/points3d`, `srf-viz/mesh3d`, `srf-viz/splats3d`, `srf-viz/scene3d` (탭의 3D 캔버스: `parts` 는 메시, `primitive` 는 충돌 도형), `srf-viz/tip_handle` (팔 끝 손잡이), `srf-viz/fill_choice` …. SWC는 페이지와 모든 플러그인에 한 벌만 돈다(`/swc.js`). `/vendor/…`(`/vendor/xterm/xterm.mjs`)는 주소 그대로 import 한다.
- 다른 라이브러리가 자기 `viz/web/front/index.ts`에서 내보낸 것은 폴더 이름으로 import 하고, 그 라이브러리의 파일에 그대로 남는다: `import { InitialPose } from 'srf-map'` → `/srf_map.js`, `import { ArmWays } from 'openarm-srf'` → `/openarm_srf.js`. 그 폴더는 옆에 있어야 하고, 뷰어가 그것도 내주어야 한다.
- `host`의 타입은 `SrfViz.Host`(`src/web/front/src/types/window.d.ts`)다. srf-viz에서 없어진 이름을 쓰면 빌드가 떨어진다. 플러그인이 전역 `window`나 `document`를 써도 떨어진다: `host.window`와 `host.window.document`를 쓴다.
- 빌드: `viz/web/front/`에서 `pnpm install` 뒤에 `pnpm build` (srf-viz와 packages 저장소가 라이브러리 옆에 있어야 한다). 그 폴더의 `build.mjs`가 그 라이브러리의 esbuild로 `index.ts`를 한 파일로 묶는다. 거기서 쓰는 플러그인 `srfViz`(`srf-viz/src/web/front/esbuild_plugin.mjs`)가 타입을 검사하고, srf-viz가 내주는 것을 파일에서 뺀다. `viz/CMakeLists.txt`에 `srf_viz_web_library(<웹 타깃>)` 한 줄이 있으면 `.ts`가 바뀌었을 때 CMake가 알아서 짓고(Node, `pnpm`, packages 저장소가 있을 때), 올려 둔 파일이 지금 소스로 만든 것이 아니면 `ctest`의 `<웹 타깃>_built`가 떨어진다.
- C++ 쪽은 `add_www`에 `artifacts/viz/web`을 주고 모듈로 `/<라이브러리>.js`를 적는다. 한 라이브러리의 패널은 모두 같은 파일이다.
- 앱의 패널도 앱의 `viz/web/`에서 똑같이 만든다: CMake에 `srf_viz_web_library(<웹 타깃> <앱 폴더>)`, `options.overlay_root`에 앱의 `artifacts/viz/web`, 모듈은 `/<앱>.js` ([multi-control-ws](https://github.com/dooboostore-robotics/srf-examples/tree/main/examples/multi-control-ws/viz/web)).
- 그 라이브러리만 쓰는 npm 패키지는 `viz/web/front/`에서 `pnpm add <패키지>`로 넣는다. 그 라이브러리의 파일 안에 들어간다.

### JS 플러그인 만들기

보통 `.js` 파일은 빌드가 필요 없다. `default`는 같은 꼴의 목록이다. `www/plugins/battery.js`:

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

브라우저가 `/plugins.json`을 가져와 저마다의 `module`을 `import()`하고, `default[이름](host, entry)`를 부른다. `default`에 그 이름이 없는 파일은 화면에 오류로 보이고, 다른 플러그인은 그대로 뜬다. `/plugins.json`에는 게이트웨이의 main이 등록부에 넣은 것만 있다.

### C++ 쪽 — `VizWebPlugin`

웹 플러그인도 저마다 C++ 클래스이고, Qt(`srf_viz::qt::VizPlugin`)와 터미널(`srf_viz::tui::Plugin`) 플러그인과 모양이 같다. `VizWeb::initialize()`가 등록된 플러그인을 모두 만들고, 페이지를 내주기 전에 `configure(VizWebHost&)`를 부른다. 그래서 첫 브라우저가 올 때 플러그인의 토픽, RPC, 파일이 준비되어 있다:

| `VizWebHost` | 하는 일 |
|---|---|
| `add_topic(TopicSpec)` | 브라우저에 토픽을 넘긴다 (`VizWebOptions::forward_topics`에 합친다. 이름이 같으면 → 바꾼다) |
| `rpc()` | `WebRpc` — 이 플러그인의 브라우저 호출을 처리할 함수를 더한다. 서비스는 `add_service`로, 로봇을 멈추는 것은 `add_stop_service`로, 읽기만 하는 것은 `add_query_service`로, 답이 큰 메시지 하나인 것은 `add_message_service`로, 액션의 목표는 `add_action`으로, 그 취소는 `add_action_cancel`로(처리하는 함수는 답과, 목표가 끝날 때까지 되물을 함수를 준다) |
| `add_www(folder)` | 정적 폴더를 내준다. 찾는 차례: `overlay_root`(앱의 www) → 플러그인 폴더들(더한 차례) → core의 www |
| `context()` | 게이트웨이의 `srf_engine::Context` |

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

JS만 있으면 되는(자기 토픽, RPC, 폴더가 없는) 플러그인은 한 줄짜리 `registry.add("battery", "Battery", "/plugins/battery.js")`로 등록한다. 등록한 차례가 탭의 차례이고, 같은 id를 다시 더하면 그 자리에서 바뀐다. 라이브러리도 이렇게 플러그인을 실어 보낼 수 있다 — 예를 들면 하드웨어 드라이버 [realsense-srf](https://github.com/dooboostore-robotics/realsense-srf), [lds03-srf](https://github.com/dooboostore-robotics/lds03-srf), [opencr-srf](https://github.com/dooboostore-robotics/opencr-srf)에는 저마다 `viz/web` 플러그인이 있고 `configure()`가 드라이버의 파일 폴더를 더한다.

### host API

| 함수 | 하는 일 |
|---|---|
| `addPanel(title, options)` → `HTMLElement` | 이 플러그인의 탭에 접을 수 있는 패널을 만들고 본문 요소를 준다 (옵션은 아래 대상 쪽의 `addPanel` 참고) |
| `addRow(parent, label, value?)` → 값 요소 | 라벨과 값 한 줄 |
| `addView({id, title, apps, closable = true, open, tools, key})` → `{tab, panel, activate(), open(), close(), setTitle()}` | 가운데 칸 위쪽 탭 줄에 새 화면 탭. 모든 화면은 기본으로 닫을 수 있다(×. 닫으면 탭만 숨고 패널은 남는다. 줄 오른쪽 끝의 **+ ▾** 메뉴로 다시 연다) — 붙박이로 둘 때만 `closable: false`. 마지막으로 열린 화면은 닫을 수 없다. 열림/닫힘은 `key`(기본 `id`)로 주소에 남는다. `open: false`: 닫힌 채 시작(**+ ▾** 메뉴에만 보인다). `tools`: `true` = 이 화면이 켜져 있는 동안 탭 줄 아래에 2D · 3D 도구 줄(Fit · 따라가기 · Grid + `addOverlay` 도구), `[{label, key}]` = 이 화면만의 설정 스위치, 없으면 도구 줄 없음. `apps`: `'scene'`(2D · 3D: 왼쪽 아래 로봇 표) 또는 `'none'` |
| `view(id)` · `views()` · `removeView(id)` | id로 화면 하나(열렸든 닫혔든), 전부, 하나 없애기 |
| `addOverlay({key, label, color, visible, tool, order, order3d, bounds(), draw2d(ctx, {worldToScreen, screenToWorld, scale, view, width, height}), draw3d(ctx, {project3d, camera, width, height})})` → 없애는 함수 | 2D와 3D 지도 위에 겹쳐 그린다. `key`가 있으면 켜고 끌 수 있고 `tool`은 창 위에 버튼을 만든다(`visible: false`면 꼭 준다. 없으면 켤 곳이 없다). 그리는 함수가 없는 key는 다른 것이 `settings`로 읽는 그냥 스위치다. `order`가 작을수록 먼저 그린다(지도 10, costmap 20, plan 30, scan 40, TF 45, odom 46, 목표 50, 기본 60, 로봇 80). `bounds()` → `{minX, minY, maxX, maxY}`가 `Fit`이 맞추는 범위다 |
| `captureMapClick(cb)` | 2D 지도의 왼쪽 누르기를 `cb({x, y}, event)`로 받는다. `null`이면 놓는다 |
| `addMapTool({active(), down(world, e), move(world, e), up(world, e), cancel()})` → 없애는 함수 | `active()`가 true인 동안 2D 지도에서 누르기 - 끌기 - 놓기 (srf-nav 목표 / 초기 위치 추정 / 경유점). `up` 대신 `cancel`: 둘째 손가락이 닿았다, 브라우저가 누르기를 끊었다, 화면이 안 보이게 되었다, 창이 포커스를 잃었다 — 이때는 아무것도 보내지 않는다. 2D 화면이 둘이어도 누르기는 한 번에 하나 |
| `add3dTool({active(), down(pointer, e) → bool, move(pointer, e), up(pointer, e), cancel()})` → 없애는 함수 | 3D 화면에서 누르기 - 끌기 - 놓기: `down`이 true를 준 도구가 끌기를 가져간다(아니면 돌리기 / 옮기기). `pointer` = `{x, y, onPlane(z) → {x, y} \| null, heightAt(x, y) → z \| null}` (srf-nav 3D 목표). `cancel`은 위와 같다 |
| `subscribe(name, cb, {kind, qos, onDemand}?)` → 없애는 함수 | 토픽을 받는다. 마지막 값이 있으면 바로 한 번 부른다. `onDemand`: 이 콜백이 있는 동안만 (큰 latched 토픽) |
| `router` | SWC의 라우터: 이 플러그인이 화면에서 고른 것을 주소에 (위 참고). `getSearchParams().getAll(이름)`, `replaceUpsertSearchParam({ 이름: [값들] })`, `[]` = 기본값 |
| `latest(name)` | 토픽의 마지막 값 |
| `registerTopic({name, kind, qos, source, subscribe, onDemand})`, `receiveTopic(name, on)`, `refreshTopics()` | 게이트웨이의 토픽 다루기 |
| `receivingText(name, origin?)` | 그 토픽의 큰 메시지가 오는 동안 `로봇에서 오는 중: 40%` 또는 `화면으로 오는 중: 40%`, 아니면 `''` |
| `callService(name, request, { timeoutMs = 10000, app }?)` → `Promise` | 서비스를 부른다 (실패하면 reject). `app` = 기준 로봇 대신 부를 로봇의 표시 `name#id` |
| `apps()` · `appLabel(origin)` · `setAppVisible(origin, on)` · `reference()` · `setReference(origin)` · `drawingApp()` | 붙은 App들 `{origin, name, id, visible, label}`, 그 이름표 `name#id`, 그리기 스위치, 기준 ★(정하면 대상도 된다), 지금 겹쳐 그리는 App(`draw2d` / `draw3d` 안에서) |
| `targets()` · `isTarget(origin)` · `setTarget(origin, on)` · `selectAllTargets()` · `selectNoTargets()` · `targetsText()` | 머리 줄의 대상들(표시), 고치기(마지막 대상은 뺄 수 없다. "모두 해제"는 ★만 남긴다), "★ robot1(…) +1" 글. 바뀐 것은 `targetChanges` · `references`로 듣는다 |
| `window` | 이 화면의 창. 전역 `window` · `document` 대신 쓴다: `host.window.document`, `host.window.setInterval`, `define(host.window)` |
| `references` · `targetChanges` · `cleared` | core의 `Observable`, `subscribe(…)`: ★이 바뀜(새 꼬리표. 옛 기준의 값을 버릴 때다. 그 뒤에 `subscribe`가 새 기준의 마지막 값을 준다), 대상이나 ★이 바뀜, 연결이 끊겨 값이 모두 비워짐 |
| `callServiceToTargets(name, request, { timeoutMs }?)` → `Promise<[{origin, value} \| {origin, error}]>` · `noteReferenceOnly(what)` | 같은 서비스를 모든 대상에 한꺼번에. 명령이 ★에만 간다는 알림 |
| `addPanel(title, {route, routeNote, allApps})` | 패널의 명령이 모든 대상에 가면 `route: 'targets'` (Teleop · SLAM · Navigation) — 기본 `'reference'`. `routeNote`는 "→ ★ …" 줄 뒤에 붙는다. `allApps: true` = 그 줄 없음 |
| `setAppLinks(map)` | 대상 고르기의 rtt 칸에 쓸 `Map(origin → {rtt_ms})` (Apps 플러그인이 넣어 준다) |
| `subscribe(name, cb, {allOrigins: true})` | 기준 ★만이 아니라 모든 App의 것을 `cb(message, origin)`으로 |
| `addSceneView({mode, title, closable, open})` | 내장 화면이 없는 ws의 하나뿐인 **2D 지도**(`mode: 'map'`) 또는 **3D 지도**(`'3d'`) 탭. 머리 줄의 대상들을 로봇 표와 함께 그린다. 늘 2D · 3D 도구 줄이 있다 |
| `setMapSource(source)` · `mapSource()` · `addSceneControl(element, mode)` · `setViewAppExtra(fn)` | 로봇 여러 대 화면의 바닥 지도, 오른쪽 아래 상자(`mode` `'3d'` = 대신 3D 화면의 점 크기 줄, 로봇이 없어도 보인다), 로봇 줄마다의 메모와 색 (위 참고) |
| `sendGoal(name, goal, { app, feedback, timeoutMs })` → `Promise<{accepted, goal_id, error, result}>` | 액션의 목표를 기준 ★이나 `app`에 보낸다. 진행은 `feedback`으로 온다. `result`는 Promise다: 끝나면 풀리고, 실패했거나 거절됐으면 까닭과 함께 거절된다. 연결이 끊기면 그 오류의 `name`이 `Disconnected`다: 로봇은 계속 하고 있을 수 있다. 안 봐도 된다 |
| `cancelGoal(name, request, { app })` · `cancelGoalToTargets(name, request)` | 취소: App 하나에 · 모든 대상에 (답은 `callServiceToTargets`와 같다) |
| `getParameters(node, names)`, `setParameters(node, params)`, `describeParameters(node, names)` | `params/get` · `params/set` · `params/describe` |
| `publishTwistToTargets(topic, linear, angular, lateral = 0, vertical = 0, to?)`, `publishJointState(topic, names, positions)` | 브라우저에서 낸다. `publishTwistToTargets`는 머리 줄의 모든 대상에 간다 (`to` = 표시 목록이면 그것을 쓴다, 예: 모두 멈춤. `pak:base`는 그 노드에게만 간다, [적는 법](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/peer-network_KO.md#app--노드-고르기)) |
| `addHint(text)` | 2D와 3D 화면 왼쪽 아래 도움말 줄에 글을 더한다 (예: `WASD teleop`) |
| `topicInfo(name)` | 게이트웨이가 아는 `{name, kind, qos, source, subscribed}` |
| `publishString(topic, text, { moves }?)` | `std_msgs/String`을 낸다 (65,535바이트까지) |
| `publish(topic, kind, payload, { moves }?)`, `Writer` | 바이너리 메시지를 낸다 (`Writer`가 payload를 만든다. kind = `net_protocol`의 Kind) |
| `bufferedAmount()` | 아직 이 브라우저를 떠나지 못한 바이트, 연결이 없으면 `Infinity`. 잇달아 내는 큰 것(카메라)은 이것이 쌓이면 거른다 |
| `plugin(name)` · `plugins()` · `requirePlugin(name, why)` · `controlPanel()` | 페이지의 다른 플러그인들, 오른쪽 탭들을 담은 요소 |
| `robotPose()`, `lookup(target, source)`, `frameTransform(frame)`, `frameTransform3d(frame)`, `transformPoint(t, x, y)`, `yawOf(q)`, `tfFrames()` | TF buffer의 자세 `{x, y, z, yaw}` (`frameTransform`: 프레임 → map 또는 odom. `frameTransform3d`: roll과 pitch까지, `{r: 3×3, t: [x, y, z]}`) |
| `urdfPrimitives(filter, visual)`, `urdfMeshItems(filter, visual)`, `urdfBoxes(filter)`, `urdfLinkFrames()`, `urdfLinkTransform(name)`, `urdfJointAxes()`, `urdfArmOrigin()`, `urdfWorkspace(pitch, q1)`, `armPoints()`, `isArmLink(name)`, `mat4Apply(m, p)` | URDF 정보 |
| `urdfTransforms(positions?)` | link → URDF 뿌리에서 본 4×4 변환. 지금의 것, 또는 준 관절값일 때의 것 (관절 → rad 나 m 의 `Map`, 빠진 관절은 0). |
| `urdfVisuals(transforms?)` · `urdfPosedLinks(path)` | 로봇의 겉모습: `<visual>`마다(메시나 그 모양) `[{name, transform, triangles, color}]`, base_link 좌표계 — `draw.mesh3d`로 그리거나, 플러그인의 canvas에 `../mesh3d.js`의 `drawParts(context2d, items, { camera, width, height }, { frame, color, alpha })`로 그린다. `transforms` = `Map(link → 4x4)`이면 그 link들만 거기에 그린다. `urdfPosedLinks(moveit_arm)`는 계획한 팔 자세의 link를 준다 |
| `draw.arrow2d`, `draw.grid2d(msgOrTopic, builder, alpha)`, `draw.grid3d`, `draw.box3d`, `draw.primitive3d`, `draw.mesh3d` | `draw2d` / `draw3d`용 그리기 도우미 |
| `fitMap()`, `toast(text, ms, ok)`, `settings` | 표시들의 `bounds()`에 화면 맞추기, 알림 (안 된 것은 빨강, `ok`가 참이면 초록), 표시 설정 객체 |
| `setArmTorque(on)`, `stopArm()`, `resetArm(target)`, `beep(freq, dur)` | 팔과 부저 RPC (`arm/*`, `buzzer` — 그 RPC를 등록한 프로젝트에서만 된다) |

`draw3d` 안에서 `info.app`은 지금 그리는 App의 표시이고, `info.drawPoints(points)`는 많은 점을 GPU(WebGL)로 그린다. `points = {key, xyz: Float32Array, color: Uint8Array, channels: 3|4, count, frame: {x, y, z, yaw}, size: [k, min, max], solid}`다. `key`는 플러그인의 버퍼마다 하나뿐인 이름이고, 점 크기는 `clamp(k / depth, min, max)` px이며, 앞의 `solid`개 뒤의 점은 흐릿하고 비치는 안개처럼 그린다. WebGL을 쓸 수 없으면 `false`를 돌려주므로 그때는 플러그인이 Canvas 2D로 그려야 한다.

`points`의 다른 필드: `style: 'Boxes'`(기본 `'Points'`, RViz PointCloud2 표시의 말)는 칸마다 음영을 넣은 정육면체를 채우고 `boxSize`가 그 한 변(m)이다(0 = 저절로: 틈이 생기지 않는 가장 작은 칸. `PointCloud2`에는 칸 크기가 들어 있지 않기 때문이다). `style: 'Voxels'`는 같은 칸을, 화면에서 3 px보다 넓은 것마다 가는 테두리를 둘러 그린다. `minPoints`(두 스타일 모두, 기본 1)는 점이 그만큼 이상인 칸만 남긴다. 점은 어느 칸이 찼는지만 말한다: 그리지 않은 칸은 비었을 수도, 한 번도 보지 못했을 수도 있다. 상자나 복셀이면 `{size}`, 곧 쓴 한 변의 길이를 돌려준다. 칸은 배열이 바뀔 때 Web Worker(`src/web/front/src/draw/point_boxes.ts`)에서 만들고, 처음 것이 준비될 때까지는 점을 보여 준다. 이웃이 없는 면만 남기고, 면이 300만 개를 넘으면 칸을 두 배로 키운다. 새 메시지일 때만 새 배열을 넘긴다.

자기 canvas와 카메라가 있는 플러그인 탭도 같은 그리기를 부른다: `import { drawPoints, decodeCloud } from '../points3d.js'`, 그다음 `drawPoints(context2d, points, {camera: {yaw, pitch, distance, tx, ty, tz}, width, height})`. `decodeCloud(message)`는 `PointCloud2`를 `[점, 불러온 것으로 표시된 점]`으로 바꾸고, `cloudReader(message)`는 점마다의 값을 바로 읽을 배열을 준다. 움직이는 카메라의 점은 표시의 `draw3d` 안에서 `drawCloudAt(info, key, message, host.frameTransform3d(message.header.frame))` 으로 그린다.

메시(`srf_msgs/Mesh`, kind 24: 바뀐 블록만)도 같은 식이다: `import { BlockMesh, drawMesh } from '../mesh3d.js'`, `subscribe` 콜백에서 `mesh.apply(message)`, 그다음 `drawMesh(context2d, mesh, info, { frame, live, loaded })`. `false` = WebGL 없음, 대신 점을 그리고 그렇다고 알린다. 구독한 뒤 `mesh.waitWhole()`을 부르고, 내는 쪽에 메시 전체를 달라고 해서(`host.callService('map/get_mesh', { topic })`, 답은 푼 메시지이고 이 브라우저에만 온다) `mesh.applyWhole(answer)`에 준다: 그 사이 온 메시지는 갖고 있다가 답보다 새것이면 적용한다. `apply`와 `applyWhole`은 메시지를 하나 잃었으면(`seq`가 건너뜀) `false`를 준다: 다시 달라고 한다. `qos: 'keep_all'`로, 메시를 보여 주는 동안만 구독한다 — 구독자가 없으면 내는 쪽이 만들지 않는다. `mesh.fill(diameter)`는 이 지름(m, `0` = 받은 그대로)까지의 남은 구멍을 Web Worker(`src/web/front/src/draw/hole_fill.ts`)에서 메워 메시와 함께 그린다. 몇 번이고 불러도 되고, `mesh.holes`가 메운 수다(일하는 동안 `null`). 규칙은 reconstruction 노드의 것이다: 구멍을 둘러싼 공이 지름보다 작고, 넓이가 가장 작게, 변은 많아야 1000개. 더한 삼각형의 약 7 %는 이미 있는 면의 뒷면에 놓인다(지도 둘에서 쟀다).

`<srf-viz-topic-picker>`(`components/TopicPicker.ts`)는 토픽을 고르는 패널 한 줄이다(RViz의 Topic 칸): `const picker = document.createElement('srf-viz-topic-picker'); picker.start(host, { label, type: 'sensor_msgs/Imu', kind: 5, topic: 'imu/data', key: 'iphone.imu', qos, onMessage, onChange, allOrigins, watch }); body.append(picker)`, 그 뒤 `picker.topic`, `available`, `choose(name)`, `ready()`. 목록에는 기준 로봇이 내는 그 타입의 토픽이 있고, 아무 이름이나 칠 수도 있다. 고른 것은 주소(`topic.<key>`)에 남고 기본 `topic`을 이긴다. 지금 아무도 내지 않는 토픽이면 그렇다고 나온다. `onMessage`는 늘 고른 토픽을 받는다. `listening: false`와 `picker.listen(true / false)`를 쓰면 필요한 동안만 받는다(큰 토픽). `qos: 'latched'`면 그 토픽은 `on_demand`가 된다.

`<srf-viz-touch-pad>`(`components/TouchPad.ts`)는 마우스나 여러 손가락으로 누르는 자리다: `pad.size = { width, height }`(x · y의 단위와 생김새, 없으면 놓인 자리만큼 CSS 픽셀), `pad.press = (touch) => …`, 점을 그리는 `pad.show(touch)`, 손을 떼는 `pad.lift()`.

가우시안 스플랫(3DGS `.ply`의 칸을 가진 `PointCloud2`): `import { SplatCloud, drawSplats } from '../splats3d.js'`, `cloud.apply(message)`, 그다음 그릴 때 `if (cloud.ready()) drawSplats(context2d, cloud, info, { frame })`. WebGL 2가 필요하다(`cloud.failed`).

`<srf-viz-time-chart>`는 탭에 살아 움직이는 선을 그린다. 칸 여러 개가 시간축 하나를 쓴다: `const chart = document.createElement('srf-viz-time-chart'); parent.append(chart)`; `chart.controls`(10 · 30 · 60초, 잠깐 멈춤)를 탭의 도구 줄에 넣고; `const cell = chart.cell({ title, unit, lines: [{ name: 'x' }, { name: 'y' }, { name: 'z' }], gap, minRange, floor, wrap, digits, optional })`(`color`를 안 적은 선은 차례대로 축의 색이다: 빨강 · 초록 · 파랑); `cell.push(message.header.stamp, [x, y, z])`; `chart.notice(text)`는 아무것도 없는 까닭을 가운데에 적고; `chart.clear()`는 다른 로봇을 골랐을 때 부른다. 마지막 60초를 갖고 있고, 선은 화소 세로줄마다 가장 작은 값과 가장 큰 값으로 줄이며, 탭이 숨어 있는 동안은 그리지 않는다. `<srf-viz-attitude>`는 x · y · z 축이 달린 상자를 그린다: `box = [0.5, 1, 0.07]`을 넣고 붙인 뒤 `set({ x, y, z, w })`.

`util.js`에는 패널을 빨리 만드는 `element`, `row`, `button`, `buttonRow`, `input`, `select`, `setLevel`, `number`, `numberDialog`, `parseFields`와, `drawPoints`용 `Style` · `Size (m)` 조절 칸인 `pointStyle(parent, name, styles)`(`Voxels`: `Size` 2 · 5 · 10 · 20 cm와 `Min points`)가 있다. 고른 것은 주소에 `name`으로 남는다(`disable(style, reason)`은 하나를 흐리게 막는다). `drawDepth(canvas, image)`는 `16UC1` 영상(`16UC1;zlib`도)을 0.2 m 파랑 ~ 3 m 빨강으로 그린다. async 다.

### 프로젝트 게이트웨이 만들기

플러그인, 토픽, RPC를 더하려면 프로젝트가 자기 main을 갖는다(`srf_viz_web`의 `main.cpp`와 같은 모양):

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

앱의 패널도 라이브러리와 같게 만든다: 소스는 `viz/web/front/`, 결과는 `artifacts/viz/web/` 의 파일 하나. CMake 에서 앱은 자기 폴더를 넘긴다: `srf_viz_web_library(my_viz_web "${CMAKE_CURRENT_SOURCE_DIR}")`.

```bash
cmake -S srf-viz -B build -DSRF_VIZ_WEB_PROJECT_DIR=/path/to/my-ws/viz/web   # the CMakeLists.txt in that folder builds the app
```

```cmake
add_executable(my_viz_web main.cpp)
target_link_libraries(my_viz_web PRIVATE srf_viz::web)
```

### 플러그인이 기대도 되는 것, 화면이 막는 것

- 페이지는 `Content-Security-Policy: script-src 'self'` 와 함께 나간다: 이 게이트웨이가 내주는 `.js` 파일만 돈다. HTML 글 안의 `<script>` · `onclick="…"`, `eval`, `new Function` 은 돌지 않으니, 바깥에서 온 글(앱 이름, 토픽 이름)이 프로그램이 될 수 없다. `addEventListener` 와 `textContent` 를 쓴다. Worker 는 `blob:` 로도 만들 수 있다.
- `tests/web/host_names.json` 에 host 객체의 이름이 있다. 하나라도 없어지면 진짜 Chrome 으로 도는 시험(`ctest` 의 `srf_viz_web_host`, Chrome 이 없으면 건너뜀)이 떨어진다. 이름을 더한 뒤에는 `node tests/web/test_host.mjs <srf_viz_web> --write`.
- `tests/web/play_page.mjs` 는 라이브러리나 앱의 시험이 쓴다: 빌드된 파일을 진짜 Chrome 에 띄우고 host 만 흉내 내니, 뷰어도 로봇도 없이 누를 때마다 무엇이 나가는지 셀 수 있다([srf-map](https://github.com/dooboostore-robotics/srf-map/blob/main/viz/tests/test_web.mjs) 이 쓴다).
- 화면 자체를 고치기 전과 뒤에, 녹화 하나로: `tests/web/inventory.mjs` 는 모든 뷰와 탭의 글 · 도움말 · 단추를(영어, 한국어, 넓은 화면, 휴대폰) 적고 없어진 것을 알려 준다. `tests/web/speed.mjs` 는 첫 그림까지의 시간과 3D 의 초당 그림 수를 잰다.
- 화면은 `src/web/front` 에서 만든다: `src/` (TypeScript, SWC 요소와 `index.html`) 와 `assets/` (`style.css`, `pin.html`, `vendor/`) → `build.sh` → `artifacts/web/`. 이 폴더는 저장소에 넣어 두며 뷰어가 내주는 폴더는 이것뿐이다. CMake 로 웹 뷰어를 빌드하면 원본이 바뀌었을 때 `build.sh` 가 저절로 돈다 (Node, `pnpm`, packages 저장소가 있을 때). `src/web/front/build.sh --watch` 는 저장할 때마다 다시 빌드한다 (화면은 새로고침. 타입 검사는 `build.sh` 와 CMake 에서만 한다). 없으면 (로봇) 저장소에 든 `dist/` 를 그대로 내준다. `dist/` 가 지금 원본으로 만든 것이 아니면 `ctest` 의 `srf_viz_web_built` 가 떨어진다. 두 가지를 합친 뒤에는 `dist` 를 손으로 합치지 말고 다시 빌드한다. 플러그인이 import 하는 모듈의 주소는 그대로다 (`/swc.js`, `/i18n.js`, `/mesh3d.js`, `/plugins/util.js` …).

## 주의할 점과 한계

- **[`--https`](#https)로 켜지 않으면 암호화하지 않는 HTTP다**: PIN과 세션 쿠키가 그대로 오간다. 같은 네트워크에서 엿들을 수 있는 사람(열린 Wi-Fi, 함께 쓰는 스위치)은 그것을 읽고 뷰어가 다시 시작할 때까지 로봇을 몰 수 있다. 믿지 못하는 네트워크에서는 `--https`를 쓰거나, 기본값 `--bind 127.0.0.1`을 두고 SSH 터널을 쓴다.
- **이 PC에서 포트를 밖으로 넘겨주지 않는다** (reverse proxy, `ssh -R` / `ssh -g`, `socat`, 터널 서비스): 그런 프로그램이 넘기는 것은 이 PC 자신에게서 온 것으로 보이고, `Host: localhost`나 `127.0.0.1`이면 PIN을 묻지 않는다. nginx의 기본이 바로 그것이라서 proxy에 닿는 누구나 들어온다. 자기 도메인 이름을 `Host`로 그대로 두는 proxy는 거절된다. HTTP로 켠 뷰어 앞에서 HTTPS로 말하는 proxy도 거절된다: 그 대신 `--https`를 쓴다.
- PIN은 웹 페이지만 지킨다. peer 포트(`--peer-port`)와 로봇 자신의 포트는 `network.security: true`일 때만 열쇠가 지킨다: 그때 누가 붙을 수 있는지 `network.clients`에 적는다(peer 포트는 `--config`). 보안은 기본이 끔이고, 그러면 같은 네트워크의 누구나 붙는다.
- `teleop` 플러그인(srf-teleop)은 `cmd_vel_teleop`에 낸다(twist_mux의 teleop 우선순위). twist_mux가 없는 앱(예: 시뮬레이터 데모)에서는 로봇이 움직이지 않는다.
- 지원하는 kind가 없는 토픽(codec 없는 타입)은 넘길 수 없다. 또 브라우저(`app.js`의 `decodeFrame`)는 **내장 kind만 푼다** — 사용자 타입(64–255)은 게이트웨이까지는 오지만 플러그인에는 `null`로 닿는다. 내 데이터를 보내는 가장 쉬운 길은 String (JSON) 토픽이다.
- srf-nav의 Navigation 패널은 `global_costmap`/`local_costmap` 노드의 파라미터를 읽으므로, 내비게이션 스택이 없으면 오류 글이 나온다(위의 첫 그림).

## 관련 문서

- [viz 개요 — Qt / 웹 / TUI 견주기](../README_KO.md)
- [앱 사이 통신](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/peer-network_KO.md) — 게이트웨이가 로봇에 붙는 법, 열쇠
- [엔진 개념](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/README_KO.md) — 토픽, 서비스, 액션, QoS
- [시뮬레이터 (srf-simulator)](https://github.com/dooboostore-robotics/srf-simulator/blob/main/README_KO.md) — 웹 뷰어로 볼 데모

## 소스 위치

- [`src/web/main.cpp`](../src/web/main.cpp) — `srf_viz_web`
- [`include/srf_viz/web/`](../include/srf_viz/web/) — `viz_web.hpp` (VizWeb, VizWebOptions), `viz_web_cli.hpp`, `viz_web_plugins.hpp`, `context_link.hpp`, `web_rpc.hpp`, `http_server.hpp`, `web_auth.hpp` (PIN, 세션, Host / Origin 검사), `websocket.hpp`
- [`src/web/`](../src/web/) — 구현 (`viz_web.cpp` 기본 토픽 목록, `web_rpc.cpp` 기본 RPC, `http_server.cpp` 주소, `channel/` 소켓 셋, 갖고 있기와 솎기)
- [`src/web/front/src/`](../src/web/front/src/) — `index.html` 과 `index.ts` (화면의 시작점: 서비스, `<body>` 의 앱, 요소들), `swc.ts` (`/swc.js`, 페이지와 플러그인이 같이 쓰는 SWC), `VizAppBody.ts` (앱 본체: 언어를 가지고, 플러그인을 부르고, 연결을 연다), `repositories/` (밖에서 오는 것: 게이트웨이, 주소, 글, 메시, 플러그인 파일), `services/` (화면이 알고 하는 일), `models/` (`App`, `AppState`, `TfTree`, `Urdf`, `Plugin` …), `messages/` (바이너리 메시지), `plugin/` (플러그인이 받는 host: `HostTopics` · `HostTargets` · `HostViews` · `HostScene` · `HostRobot` 이 필요한 서비스를 주입받고, `HostPage` 가 모으고, `PluginHost` 가 플러그인 하나의 몫을 더한다: 자기 이름으로 토픽을, 자기 탭에 패널을), `pages/` (`index.ts`: 하나뿐인 페이지, 쿼리만 바뀐다), `components/`, `styles/GlobalStyle.ts` (`t('키')` 의 글은 모든 언어로 화면에 있고, 이것이 하나만 보인다), `types/` (`window.d.ts`, `SrfViz.Host`: 모든 플러그인이 받는 것. 플러그인은 자기 것을 `&` 로 더한다), `utils/` (작은 함수들), `draw/` (WebGL), `plugins/` (`apps.ts`, `diagnostics.ts`: 뷰어에 딸려 오는 플러그인), `plugin-parts/` (플러그인이 아니라 플러그인들이 같이 쓰는 부품. 주소는 `/plugins/util.js` …). [`assets/`](../src/web/front/assets/) — `style.css`, `vendor/`, `pin.html` (들어오기 전에 내주는 단 하나의 파일)
- [`net_protocol.hpp`](https://github.com/dooboostore-robotics/srf-engine/blob/main/include/srf_engine/net/net_protocol.hpp) (srf-engine) — 프레임 종류와 kind 번호
