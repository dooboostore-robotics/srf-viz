// 지도 화면 시나리오 (TUI): 실제 토픽 (map · tf) → 그림 · 겹침 켜고 끄기 · 로봇 표시
#include <chrono>
#include <thread>

#include "features/map/tui/map_plugin.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_tf/tf_topics.hpp"
#include "srf_viz/core/map/layers/grid_layer.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/testing/tui_driver.hpp"
#include "support/check.hpp"

using namespace srf_viz;
using namespace std::chrono_literals;

TEST(tui_map_page_draws_map_robot_and_toggles_layers) {
  srf_engine::Context context;
  srf_engine::Node robot(context, "robot", {{"node_diagnostics_period", 0.0}});
  tui::App app(context, {.title = "t"});
  app.install(std::make_unique<features::MapTuiPlugin>());
  tui::TuiDriver drive(app, 110, 34);

  srf_engine::msgs::OccupancyGrid grid;
  grid.info.width = 60;
  grid.info.height = 30;
  grid.info.resolution = 0.1;
  grid.info.origin.orientation.w = 1.0;
  grid.data.assign(1800, 0);
  for (int x = 0; x < 60; ++x) grid.data[static_cast<std::size_t>(15 * 60 + x)] = 100;
  robot.publish("map", grid, srf_engine::QOS_LATCHED);
  srf_engine::msgs::TFMessage tf;
  srf_engine::msgs::TransformStamped t;
  t.header.frame_id = "map";
  t.child_frame_id = "base_footprint";
  t.transform.translation.x = 3.0;
  t.transform.translation.y = 1.0;
  t.transform.rotation.w = 1.0;
  tf.transforms.push_back(t);
  for (int i = 0; i < 100 && !app.frames().pose("base_footprint"); ++i) {
    robot.publish(srf_tf::TF_TOPIC_NAME, tf, srf_engine::QOS_TF);
    std::this_thread::sleep_for(10ms);
  }
  CHECK(app.frames().pose("base_footprint").has_value());

  drive.press("g");  // 탭 글자 = 바로 지도 탭
  CHECK(drive.shows("Main › Map"));
  CHECK(app.window().focus() == tui::Window::Focus::Main);  // 지도가 먼저 키를 받는다
  CHECK(drive.shows("●"));                                    // 로봇
  CHECK(drive.shows("1 ● Occupancy map"));                         // 지도 위 보기 도구 줄  CHECK(drive.shows("○ map 원점 (M)"));
  auto* layer = app.map().layer("map");
  CHECK(layer != nullptr);
  drive.press("1");  // 지도에서 숫자 = 그 겹침 켜고 끄기
  CHECK(drive.shows("1 ○ Occupancy map"));
  CHECK(!layer->visible());
  // 왼쪽 칸 Displays 묶음 (처음엔 접힘): 머리 Enter 로 펴고, 줄 Enter 로 켜고 끄기
  CHECK(drive.shows("▸ Displays"));
  drive.press("shift+tab");
  CHECK(app.window().focus() == tui::Window::Focus::Left);
  drive.press("enter");
  CHECK(drive.shows("▾ Displays"));
  CHECK(drive.shows("○ Occupancy map"));
  drive.press("down").press("enter");
  CHECK(layer->visible());
  CHECK(drive.shows("● Occupancy map"));
  drive.press("enter").press("[");  // 다시 끄고 · 왼쪽 칸 접기
  CHECK(!layer->visible());
  CHECK(!drive.shows("Displays"));
  CHECK(app.window().focus() == tui::Window::Focus::Right);
}
