[English](qt-plugins.md) · 한국어

# Qt 뷰어 플러그인

Viz의 핵심 패널은 `VizWindow`에 박혀 있지 않다. 필요한 플러그인만 골라 붙인다.

srf-viz에 들어 있는 것(`srf_viz::qt::register_qt_plugins(registry, {...})`가 이 id를 받는다. `srf_viz_qt`는 기본으로 `diagnostics,apps`를 켜고 `--plugins`로 바꾼다):

- `diagnostics` — 전체 상태와 항목별 상태 (`src/qt/plugins/diagnostics/`)
- `apps` — Apps 화면: `srf/apps`를 내는 App마다 카드 하나, 그 토픽과 서비스 (`src/qt/plugins/apps/`)
- `resources` — 컴퓨터 상태(코어마다 CPU, RAM, 스왑, GPU, 온도): [srf-system-agent](https://github.com/dooboostore-robotics/srf-system-agent)의 `viz/qt`로 옮겼다 (`srf_system_agent::viz::register_qt_plugins`, target `srf_system_agent::viz_qt`).
- `teleop` — 방향 패드, 속도, W/A/S/D · U/O · I/K 키: [srf-teleop](https://github.com/dooboostore-robotics/srf-teleop)의 `viz/qt`로 옮겼다 (`srf_teleop::viz::register_qt_plugins`, target `srf_teleop::viz_qt`).

어떤 라이브러리의 타입이 필요한 패널은 그 라이브러리에 있고 같은 등록부로 더한다: `maps`(지도: 불러오기/저장/지우기/내리기/복사)는 [srf-map](https://github.com/dooboostore-robotics/srf-map/blob/main/README_KO.md#뷰어-플러그인)(`srf_map::viz::register_qt_plugins`), `slam`(SLAM 시작/멈춤, 적용된 구성)과 `navigation`(초기 위치 추정, 목표, 미리보기/출발/취소)은 [srf-nav](https://github.com/dooboostore-robotics/srf-nav#viewer-plugins)(`srf_nav::viz::register_qt_plugins`)에서, `moveit`(MoveIt 탭: TCP 목표를 끌고, 계획하고, 미리 보고, 실행)과 `manipulator`(관절 슬라이더, 그리퍼, 토크/로봇의 자세/팔 멈추기/Reset)는 [srf-manipulation](https://github.com/dooboostore-robotics/srf-manipulation#viewer-plugins)(`srf_manipulation::viz::register_qt_plugins`)에서 온다. 프로젝트만의 패널(팔 움직임 계획, 학습한 controller 등)도 프로젝트가 같은 방법으로 더한다.

쓰는 법:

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

`VizWindow`는 **바탕 화면만** 만든다: 머리 줄, 왼쪽의 고른 App 토픽, 도구 줄이 있는 2D와 3D 보기, 오른쪽 패널. 자리와 색은 모두 웹 뷰어와 같다.
SLAM, 지도, 목표, teleop, 팔 패널은 모두 플러그인이다. 키를 더하는 플러그인은 스스로 알린다: `host.add_hint(글)`로 보기 아래 줄에 자기 키를 적고, 보기 위에 필요한 스위치는 `host.add_display_tool(key)`로 부탁한다: `model` · `collision` · `axes` · `joint_axes` · `scan` · `global_costmap` · `local_costmap`. 플러그인이 직접 그리는 것이면 `host.add_display_tool(key, 글)`로 부탁한다(처음에 켜져 있고, 플러그인이 `scene().enabled(key)`를 묻는다). `host.add_3d_control(위젯)`은 3D 보기 아래의 점 크기 줄에 조절 칸을 넣는다. 두 보기의 오른쪽 아래에 자기 상자를 두려면 `host.add_scene_control(make)`, 앱마다 그리는 것이 있으면 `host.app_overlays()->add_column(AppOverlays::kMarkers)`로 앱 표에 칸을 더한다: `model().drawn_apps()` 가운데 `draws(app, layer)`가 참인 앱마다 `AppScope(app)` 안에서 그린다.
`VizOptions::builtin_views = false`(웹의 `builtin_views`처럼 여러 App을 보는 뷰어)면 2D와 3D 보기는 `apps` 플러그인의 탭 다음에 "2D 지도", "3D 지도"로 온다.
`Viz`가 Context, 창, 플러그인 불러오기, 타이머, 스크린샷, 끝내기를 맡고,
`main.cpp`는 밖에서 받은 값을 `VizOptions`로 넘기기만 한다.

## 로봇 모델

`host.model().robot_model()`(`qt/robot_model.hpp`)은 모든 Qt 화면이 그리는 로봇이다: `visuals(lookup)` · `collisions(lookup)`은 `lookup(link)`가 변환을 돌려주는 link의 부품을 삼각형과 색(URDF 재질, 없으면 link 이름으로 정한 색)과 함께 준다. `posed_links(chain)`은 팔의 link를 다른 자세로 옮기고, `draw_from_above`는 2D 화면에 부품을 그리며, `draw_note`는 읽지 못한 메시를 맨 아래 한 줄로 적는다. 화면 스레드에서만 부른다.

## 마지막 값

`host.model().latest<T>(topic, qos)`는 그 토픽의 마지막 메시지다: 기준 ★의 것, `AppScope(app)` 안에서는 그 App의 것. 보낸 적이 없으면 `nullptr`. 처음 부를 때 구독하므로, 바로 필요한 값이면 `initialize()`에서 한 번 부른다. 화면 스레드에서만 부른다. `scan()`, `map()`, `plan()` …은 뷰어가 스스로 그리는 토픽의 같은 것이다.

## 3D의 point cloud

장면을 덮는 것(점, 상자, 면)은 깊이 버퍼가 있는 그림 한 장에 CPU로 그린다: 플러그인이 `SceneView::add_underlay`에서 그리는 `srf_viz::qt::SceneCanvas`(`qt/scene_canvas.hpp`)다(바닥 지도 위, 경로와 로봇 아래). 보는 자리와 데이터가 그대로면 그림을 다시 쓰고(데이터가 바뀌면 `refresh()`), 보는 자리가 움직이는 동안은 그리는 함수에 `moving`을 준다. 그 함수가 빨리 하느라 거칠게 그렸으면 `true`를 돌려주고, 멈춘 뒤에 다시 불린다. `frame_to_clip(model, map_to_clip, app, frame)`은 어느 App의 프레임이든 그 안의 자리를 준다.

`srf_viz::core::draw_points`(`core/point_boxes.hpp`)는 점 묶음(`core::decode_points`가 `PointCloud2`를 읽는다)을 웹처럼 가까울수록 커지는 네모로 그린다. 모양을 고르게 하려면 `srf_viz::qt::PointStyle`(`qt/point_style.hpp`)을 쓴다: `Style`(`Points` · `Boxes` · `Voxels`, 그리고 3D 지도의 `Mesh`처럼 플러그인이 직접 그리는 말)과 `Size (m)` 조절 칸이고 고른 것은 `QSettings`에 남는다. `srf_viz::qt::PointCloudLayer`(`qt/point_cloud_layer.hpp`)가 점 묶음 하나를 그 모양으로 그린다. Boxes는 cloud의 칸을 채워 틈 없이 잇고, 크기 0이면 칸 크기를 스스로 찾는다. Voxels는 같은 칸을 고른 크기(2 · 5 · 10 · 20 cm, 처음은 5 cm)로, 저마다 가는 테두리를 둘러 그리고, 점이 `Min points`개 이상인 칸만 그린다.

`srf_viz::qt::picture_of(image)`(`qt/picture.hpp`)는 image 메시지의 `QImage`다: jpeg, `rgb8`, `bgr8`, 그리고 깊이(`16UC1`)는 웹의 `drawDepth`처럼 0.2 m 파랑에서 3.0 m 빨강까지다.

`srf_viz::core::BlockMesh`(`core/block_mesh.hpp`)는 `srf_msgs/Mesh`를 갖고 있다가(`apply(message)`, `false` = 메시지를 하나 잃었다. 구독한 뒤 `wait_whole()`, 그다음 `apply_whole(get_mesh의 답)`로 합류한다) CPU로 그린다: `SceneCanvas`의 그리는 함수에서 `mesh.draw(screen, canvas, {live, loaded})`를 부른다. `core::decode_splats(cloud)`(`core/splats.hpp`)는 `map_splats_loaded`의 가우시안 스플랫을 읽고, `splats->draw(screen, canvas, step)`로 같은 방법으로 그린다(`step` 2 = 움직이는 동안 절반 크기). 스플랫 500 000개는 코어 4개에서 한 장에 0.1 – 0.3초 걸린다. `core::fill_holes(vertices, triangles, diameter)`(`core/hole_fill.hpp`)는 `mesh.gather()`에 남은 구멍을 메우고 결과는 웹의 `src/web/front/src/draw/hole_fill.ts`와 같다. 삼각형 100만 개에 1초쯤 걸리므로 작업 스레드에서 부른다.

`srf_viz::qt::FillBox`(`qt/fill_box.hpp`)는 구멍 메우기를 고르는 칸이다(없음 · 지름을 정하는 작은 구멍 · 모두, `FillChoice::full = false`면 없음 · 지름만): `render(core::FillChoice)`가 보여 주고, 사람이 고른 것은 콜백이 받는다. 규칙은 `core/fill_choice.hpp`에 있고 터미널은 `tui/fill_ask.hpp`를 쓴다.

`srf_viz::qt::TimeChartView`(`qt/time_chart.hpp`)는 살아 움직이는 선을 그린다. 칸 여러 개가 시간축 하나를 쓴다: `std::shared_ptr<core::TimeChart>`를 만들고, `add_cell({...})`, 구독 콜백이 어느 스레드에서든 `push(cell, stamp, values, TimeChartView::now())`, `view->controls()`(10 · 30 · 60초, 잠깐 멈춤)를 탭의 도구 줄에 넣고, 아무것도 없는 까닭을 `set_notice(text)`로 알린다. `srf_viz::qt::AttitudeView`(`qt/attitude_view.hpp`)는 x · y · z 축이 달린 상자를 그린다: `set(quaternion)`.

`srf_viz::qt::TopicPicker`(`qt/topic_picker.hpp`)는 토픽을 고르는 한 줄이다(RViz의 Topic 칸): `new TopicPicker(host.model(), {"imu", "sensor_msgs/Imu", "imu/data", "iphone.imu"}, panel)` — 라벨, 타입, 기본 토픽, `QSettings` 키. `topic()`을 구독하고 `changed(topic)`가 오면 다시 구독한다. `available()`은 기준 로봇이 지금 그것을 내는지 알려 준다.
