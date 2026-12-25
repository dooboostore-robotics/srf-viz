// 지도 계산 시험: 벽 우선 피라미드 · Viewport · 도구 · MapScene.
#include <cmath>
#include <numbers>

#include "srf_viz/core/map/map_scene.hpp"
#include "srf_viz/core/map/center_snap.hpp"
#include "srf_viz/core/map/layers/grid_layer.hpp"
#include "srf_viz/core/map/tools.hpp"
#include "srf_viz/core/queue_dispatcher.hpp"
#include "srf_viz/core/static_transforms.hpp"
#include "srf_engine/context.hpp"
#include "support/check.hpp"

using namespace srf_viz::core;

namespace {

srf_engine::msgs::OccupancyGrid make_grid(int w, int h, double res) {
  srf_engine::msgs::OccupancyGrid g;
  g.info.width = static_cast<std::uint32_t>(w);
  g.info.height = static_cast<std::uint32_t>(h);
  g.info.resolution = res;
  g.info.origin.orientation.w = 1.0;
  g.data.assign(static_cast<std::size_t>(w * h), 0);
  return g;
}

// 그린 것만 세는 가짜 화면
class CountingPainter final : public MapPainter {
 public:
  Viewport vp;
  int grids = 0, arrows = 0, crosshairs = 0;
  const Viewport& viewport() const override { return vp; }
  void grid(const MapGrid&) override { ++grids; }
  void costmap(const CostGrid&) override {}
  void line(Point2, Point2, Color, double) override {}
  void polygon(std::span<const Point2>, Color, std::optional<Color>) override {}
  void dot(Point2, Color, double) override {}
  void arrow(Pose2, double, Color) override { ++arrows; }
  void text(Point2, std::string_view, Color) override {}
  void crosshair(Color) override { ++crosshairs; }
};

}  // namespace

TEST(pyramid_keeps_thin_walls) {
  auto g = make_grid(8, 8, 0.1);
  g.data[3 * 8 + 5] = 100;  // 벽 한 칸
  g.data[0] = -1;           // 모름
  MapGrid grid(g);
  CHECK(grid.cell(0, 5, 3) == Cell::Occupied);
  CHECK(grid.cell(1, 2, 1) == Cell::Occupied);  // 2×2 로 줄여도 벽
  CHECK(grid.cell(3, 0, 0) == Cell::Occupied);  // 1×1 까지
  CHECK(grid.cell(0, 0, 0) == Cell::Unknown);
  CHECK(grid.cell(1, 0, 0) == Cell::Free);  // 빈 곳이 모름을 이긴다
  CHECK(grid.cell(0, -1, 0) == Cell::Outside);
  CHECK(grid.at(0, {0.55, 0.35}) == Cell::Occupied);
}

TEST(grid_origin_rotation_round_trips) {
  auto g = make_grid(10, 4, 0.5);
  g.info.origin.position.x = 2.0;
  g.info.origin.position.y = -1.0;
  g.info.origin.orientation.z = std::sin(std::numbers::pi / 4);  // 90°
  g.info.origin.orientation.w = std::cos(std::numbers::pi / 4);
  GridFrame frame(g.info);
  const Point2 c = frame.center(3, 1);
  const auto [ix, iy] = frame.index(0, c);
  CHECK(ix == 3 && iy == 1);
}

TEST(viewport_round_trip_and_zoom_anchor) {
  Viewport vp;
  vp.resize(100, 50);
  vp.center_on({3, 4});
  vp.set_scale(0.1);
  const Point2 s = vp.to_screen({5, 2});
  const Point2 w = vp.to_world(s);
  CHECK(std::abs(w.x - 5) < 1e-9 && std::abs(w.y - 2) < 1e-9);
  const Point2 anchor{80, 10};
  const Point2 before = vp.to_world(anchor);
  vp.zoom(2.0, &anchor);
  const Point2 after = vp.to_world(anchor);
  CHECK(std::abs(before.x - after.x) < 1e-9 && std::abs(before.y - after.y) < 1e-9);
  CHECK(std::abs(vp.scale() - 0.05) < 1e-12);
  CHECK(vp.level(0.05) == 0);
  vp.set_scale(0.4);
  CHECK(vp.level(0.05) == 3);
}

TEST(pose_tool_by_keys_commits_once_and_returns_to_view) {
  MapScene scene;
  scene.viewport().center_on({1.0, 2.0});
  std::optional<Pose2> got;
  scene.set_tool(std::make_unique<PoseTool>("목표", palette::kGoal, [&](Pose2 p) { got = p; }));
  CHECK(scene.on_key(Key("[")));
  CHECK(scene.on_key(Key("enter")));
  CHECK(got && std::abs(got->x - 1.0) < 1e-9 && std::abs(got->yaw - std::numbers::pi / 12) < 1e-9);
  CHECK(scene.tool().title() == "View");  // 한 번 찍으면 끝
}

TEST(pose_tool_by_pointer_drag_sets_heading) {
  MapScene scene;
  std::optional<Pose2> got;
  scene.set_tool(std::make_unique<PoseTool>("initialpose", palette::kStart, [&](Pose2 p) { got = p; }));
  scene.on_pointer({PointerEvent::Kind::Press, {0, 0}});
  scene.on_pointer({PointerEvent::Kind::Move, {0, 1}});
  scene.on_pointer({PointerEvent::Kind::Release, {0, 1}});
  CHECK(got && std::abs(got->yaw - std::numbers::pi / 2) < 1e-9);
}

TEST(waypoint_tool_add_remove_commit) {
  MapScene scene;
  std::vector<Pose2> sent;
  scene.set_tool(std::make_unique<WaypointTool>(std::vector<Pose2>{}, [&](const std::vector<Pose2>& p) { sent = p; }));
  scene.on_key(Key("enter"));
  scene.viewport().center_on({1, 0});
  scene.on_key(Key("enter"));
  scene.on_key(Key("enter"));
  scene.on_key(Key("backspace"));
  scene.on_key(Key("g"));
  CHECK(sent.size() == 2);
}

TEST(scene_keys_pan_stops_following_and_esc_cancels_tool) {
  MapScene scene;
  CHECK(scene.following());
  const Point2 before = scene.cursor();
  CHECK(scene.on_key(Key("right")));
  CHECK(!scene.following());
  CHECK(scene.cursor().x > before.x);
  CHECK(scene.on_key(Key("r")) && scene.following());
  scene.set_tool(std::make_unique<PointTool>("마커", palette::kMarker, [](Point2) {}));
  CHECK(scene.on_key(Key("esc")));
  CHECK(scene.tool().title() == "View");
  CHECK(!scene.on_key(Key("esc")));  // 보기 도구에서 Esc 는 지도가 안 먹는다 (Window 가 메뉴로)
}

TEST(scene_draws_layers_tool_and_crosshair) {
  MapScene scene;
  CountingPainter painter;
  scene.set_tool(std::make_unique<PoseTool>("목표", palette::kGoal, [](Pose2) {}));
  scene.draw(painter);
  CHECK(painter.arrows == 1 && painter.crosshairs == 1);
  scene.set_crosshair(false);
  painter.arrows = painter.crosshairs = 0;
  scene.draw(painter);
  CHECK(painter.arrows == 0 && painter.crosshairs == 0);  // 포인터 화면: 누르기 전엔 방향선 없음
}

TEST(grid_layer_follows_focus_robot_not_only_version) {
  srf_engine::Context context;
  QueueDispatcher dispatcher;
  Robots robots(context, dispatcher);
  TopicSlot<srf_engine::msgs::OccupancyGrid> slot("map", dispatcher, robots);
  slot.accept("a", make_grid(10, 10, 0.1));
  slot.accept("b", make_grid(20, 5, 0.1));
  GridLayer layer("map", "지도", slot);
  robots.set_focus("a");
  CHECK(layer.grid().frame().width() == 10);
  robots.set_focus("b");  // 판 (version) 은 그대로 — 메시지가 바뀌었으니 다시 만들어야
  CHECK(layer.grid().frame().width() == 20);
}

// 기준 ★ 로봇의 지도 (가장 최근 값이 아니라) — 로봇마다 지도가 달라 번갈아 바뀌던 것. 기준이 안 내는 토픽은 비어 있다
TEST(map_draws_the_reference_robots_values) {
  srf_engine::Context context;
  QueueDispatcher dispatcher;
  Robots robots(context, dispatcher);
  robots.seen("robot2");
  robots.seen("robot1");
  dispatcher.drain();
  TopicSlot<srf_engine::msgs::OccupancyGrid> slot("map", dispatcher, robots);
  slot.accept("robot1", make_grid(10, 10, 0.1));
  slot.accept("robot2", make_grid(20, 5, 0.1));  // 나중에 왔어도
  CHECK(robots.focus() == "robot2" && robots.shown() == "robot2");  // 처음 붙은 로봇이 기준
  CHECK(slot.latest()->info.width == 20);
  robots.set_focus("robot1");
  CHECK(slot.latest()->info.width == 10);
  TopicSlot<srf_engine::msgs::OccupancyGrid> only2("camera_map", dispatcher, robots);  // 기준 robot1 은 안 낸다
  only2.accept("robot2", make_grid(20, 5, 0.1));
  CHECK(only2.latest() == nullptr);  // 다른 로봇 것을 섞지 않는다
  robots.set_focus("robot2");
  CHECK(robots.shown() == "robot2" && slot.latest()->info.width == 20);
}

TEST(static_transforms_per_robot) {
  StaticTransforms statics;
  srf_engine::msgs::TransformStamped t;
  t.header.frame_id = "base_link";
  t.child_frame_id = "laser";
  statics.remember("a", t);
  t.child_frame_id = "camera";
  statics.remember("b", t);
  t.transform.translation.x = 1.0;
  statics.remember("b", t);  // 같은 자식 = 최신으로
  CHECK(statics.of("a").size() == 1 && statics.of("a")[0].child_frame_id == "laser");
  CHECK(statics.of("b").size() == 1 && statics.of("b")[0].transform.translation.x == 1.0);
  CHECK(statics.of("").size() == 2);
}

TEST(center_snap_moves_to_corridor_middle_not_through_walls) {
  // 4 m × 3 m, 0.1 m 칸. y = 0.0..0.1 · 1.9..2.0 벽 → 복도 가운데 y ≈ 1.0. 복도 위쪽 (y > 2) 은 다른 방
  auto g = make_grid(40, 30, 0.1);
  for (int x = 0; x < 40; ++x) {
    g.data[static_cast<std::size_t>(0 * 40 + x)] = 100;
    g.data[static_cast<std::size_t>(19 * 40 + x)] = 100;
  }
  MapGrid grid(g);
  const CenterSnap snap;
  const auto r = snap.snap(grid, {2.0, 0.35});  // 아래 벽 가까이 찍음
  CHECK(r.moved);
  CHECK(std::abs(r.point.y - 0.95) < 0.15);    // 가운데 쪽으로
  CHECK(r.point.y < 1.9);                      // 벽 너머 (위 방) 로 가지 않는다
  CHECK(r.clearance && *r.clearance > 0.5);
  const auto on_wall = snap.snap(grid, {2.0, 0.05});  // 벽 위 → 그대로
  CHECK(!on_wall.moved && !on_wall.clearance);
  const auto middle = snap.snap(grid, {2.0, 0.95});   // 이미 가운데 → 그대로
  CHECK(!middle.moved);
}

TEST(waypoint_tool_snaps_with_center_snap_and_toggle) {
  auto g = make_grid(40, 30, 0.1);
  for (int x = 0; x < 40; ++x) {
    g.data[static_cast<std::size_t>(0 * 40 + x)] = 100;
    g.data[static_cast<std::size_t>(19 * 40 + x)] = 100;
  }
  const MapGrid grid(g);
  const CenterSnap center;
  MapScene scene;
  WaypointTool tool({}, nullptr, [&](Point2 p) { return center.snap(grid, p).point; });
  scene.viewport().resize(100, 100);
  scene.viewport().center_on({2.0, 0.35});
  CHECK(tool.on_key(Key("enter"), scene));
  CHECK(std::abs(tool.points().back().y - 0.95) < 0.15);
  CHECK(tool.on_key(Key("a"), scene) && !tool.snapping());
  CHECK(tool.on_key(Key("enter"), scene));
  CHECK(std::abs(tool.points().back().y - 0.35) < 1e-6);
  CHECK(tool.on_key(Key("a"), scene) && tool.snapping());
  scene.viewport().center_on({2.0, 0.40});  // 옮기면 1번 점과 겹친다 → 찍은 자리 그대로
  CHECK(tool.on_key(Key("enter"), scene));
  CHECK(std::abs(tool.points().back().y - 0.40) < 1e-6);
}

TEST(map_grid_known_cells_and_scene_fits_the_map_not_far_costmaps) {
  srf_engine::Context context;
  QueueDispatcher dispatcher;
  Robots robots(context, dispatcher);
  auto map = make_grid(100, 50, 0.1);  // 10 m × 5 m
  map.data[0] = -1;                     // (0.05, 0.05) 모르는 칸
  TopicSlot<srf_engine::msgs::OccupancyGrid> map_slot("map", dispatcher, robots);
  TopicSlot<srf_engine::msgs::OccupancyGrid> cost_slot("global_costmap/costmap", dispatcher, robots);
  map_slot.accept("a", map);
  auto big = make_grid(400, 400, 0.5);  // 200 m × 200 m costmap
  big.info.origin.position.x = -100;
  big.info.origin.position.y = -100;
  cost_slot.accept("a", big);
  MapScene scene;
  scene.viewport().resize(100, 50);
  scene.add_layer<GridLayer>("global_costmap", "전역 costmap", cost_slot);
  scene.add_layer<GridLayer>("map", "지도", map_slot);
  scene.update();
  CHECK(scene.viewport().scale() < 0.2);  // 10 m 지도가 100 칸에 — 200 m costmap 에 맞추면 2 m/칸
  const auto& grid = dynamic_cast<const GridLayer&>(*scene.layer("map")).grid();
  CHECK(grid.known({5.0, 2.5}) && !grid.known({0.05, 0.05}) && !grid.known({-11.98, 0.64}));
  scene.on_key(Key("-"));  // 손으로 확대를 바꾸면 다시 맞추지 않는다
  const double scale = scene.viewport().scale();
  scene.update();
  CHECK(scene.viewport().scale() == scale);
}
