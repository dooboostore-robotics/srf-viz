[English](tui.md) · 한국어

# tui/ — 터미널 뷰어

로봇에 SSH로 들어가서, 또는 데스크톱이 없는 장치에서 쓰는 뷰어다. [FTXUI](https://github.com/ArthurSonzogni/FTXUI) 위에, [tui-design.md](tui-design_KO.md)에 적힌 객체 짜임(App · Window · Page · Menu · Dialog · View)으로 만들었고 **모든 기능이 플러그인이다**.

```bash
./build/tui/srf_viz_tui --server 127.0.0.1:9000 [--server HOST:PORT]... [--secret-key-file FILE] [--server-public-key KEY] [--config APP_YAML] [--plugins map,topics,log] [--title T] [--fixed-frame F] [--lang en|ko]
```

`?`는 지금 화면의 키를 보여 준다. `q` · Ctrl+C로 끝낸다(도는 동안 엔진 로그는 `$TMPDIR/srf_viz_tui.log`로 간다). 터미널이 깨져 보이면 `Ctrl+L`로 모두 다시 그린다. `--server`의 기본은 `127.0.0.1:9000`, `--title`은 `srf viz`, `--fixed-frame`은 `map`이다. `--lang en|ko`로 화면의 언어를 고른다(없으면 시스템 언어: `LC_ALL`, `LC_MESSAGES`, `LANG`). `L` 키로 도중에 바로 바꿀 수 있고, 끌 때까지 간다. `--peer-port PORT`는 다른 srf 앱이 이 뷰어를 거쳐 붙도록 포트를 연다.

바뀐 칸만, 많아야 1초에 열 번(키를 누를 때마다 한 번 더) 쓰고, 바뀐 것이 없으면 아무것도 쓰지 않는다. SSH로 보라고 만든 것이다. locale이 UTF-8이 아니라고 하거나(`LANG=C`) `TERM=dumb`이면 막대와 상자를 ASCII로 그린다. 색이 없는 터미널에서도 굵은 글씨와 반전은 남는다. 한국어 글은 그대로 보낸다.

## 기본 플러그인 (src/tui/plugins/)

| id | 하는 일 |
|---|---|
| `map` | 함께 쓰는 지도 (격자 · costmap · scan · 로봇 · 경로), 층마다 켜고 끄기 |
| `topics` | 고른 App의 토픽 (고르지 않은 App은 보내지 않는다), App마다 한 묶음 (이름에서 `Enter` · `Space`로 접는다). **연 것 하나만** 구독한다 (속도 · 크기 · JSON) |
| `log` | `rosout`, 수준 거르기와 알림 |
| `diagnostics` | 전체 상태와 모든 항목 |
| `apps` | `srf/apps`를 내는 App마다 카드 하나; `a`는 App에게 이 뷰어로 붙어 오라고 부탁한다([나에게 붙여줘](web_KO.md)) |

`--plugins`가 없으면 `by_default = true`로 더한 플러그인이 모두, 더한 차례대로 들어간다.

라이브러리의 기능은 저마다의 `viz/tui`(target `<lib>::viz_tui`)에 있고, 화면과 상관없는 모델은 `viz/core`(`<lib>::viz_core`, Qt 패널과 함께 씀)에 있다: 예를 들면 srf-nav `NavigationTuiPlugin` · `SlamTuiPlugin`, srf-map `MapsTuiPlugin`, srf-tf `FramesTuiPlugin`, srf-system-agent `ResourcesTuiPlugin`, [srf-teleop](https://github.com/dooboostore-robotics/srf-teleop) `TeleopTuiPlugin` (`teleop` · `teleop_drone`).

## 플러그인 만들기

플러그인은 `install`에서 `App`을 한 번 받아 경로(route), 주 메뉴 줄, 상태 칸, 지도 층을 더한다(아무 `viz/tui/*_plugin.cpp`나 보면 된다, 예: opencr-srf):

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

읽고 계산하는 일은 `core` 클래스(FTXUI 없음)에 둬서 Qt 패널과 테스트도 쓰게 한다. 페이지는 그리기만 한다.

### 막대, 물결 같은 작은 그림

`core::Line`에는 글 옆에 값과 작은 그림을 달 수 있다. 숫자만 넣으면 뷰어가 폭을 정하고 페이지 전체의 칸을 맞춘다(라벨을 빈칸으로 맞추지 않는다):

```cpp
lines.push_back({.text = tr("Battery"), .figure = core::Progress{0.73}, .value = core::percent(0.73), .note = "11.8 V"});
// Battery  ██████████████▌·····  73%  11.8 V
```

| 그림 | 쓰는 곳 | 생김새 |
|---|---|---|
| `Progress{ratio}` | 끝을 아는 일이나 양 (배터리, CPU, 메모리) | `█████▎····` |
| `Flow{}` | 끝을 모르는 것을 기다릴 때. 저절로 움직이는 그림은 이것뿐이다 | `··░▒▓██···` |
| `Wave{values, top}` | 최근의 흐름이 중요한 값 (Hz, 지연, 속도). `top = 0`이면 평소 값이 가운데에 온다 | `▄▄▅▄▁▄▄█▄` |
| `Lights{tones}` | 켜지거나 꺼진 여러 가지. `Dim`이 꺼짐 | `● ● ○ ●` |
| `Journey{ratio}` | 목표로 가는 로봇 | `━━━●▸────○` |

`NaN`은 모름이다. `core::Trail`은 물결용으로 마지막 값 60개를 갖고 있고, 장치의 숫자로 된 진단 값이면 `core::DeviceStatus::history(key)`에 이미 있다. 계속 늘기만 하는 카운터는 `core::steps(history)`를 물결로 그린다.

### 프로젝트 앱에 더하기

프로젝트가 자기 `main`을 갖는다: 실행기 + 기본 플러그인 + 자기 것 (`src/tui/main.cpp`처럼).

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
