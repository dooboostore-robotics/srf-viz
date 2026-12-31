// The eye and the tools of the 3D scene, without a widget
#include <QObject>

#include <chrono>
#include <cmath>
#include <optional>
#include <thread>

#include "scene/scene_camera.hpp"
#include "scene/tools/arm_target.hpp"
#include "scene/tools/camera_tool.hpp"
#include "scene/tools/goal_tool.hpp"
#include "scene/tools/pick_point.hpp"
#include "scene/tools/pose_tool.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/node.hpp"
#include "srf_viz/qt/viz_model.hpp"
#include "support/check.hpp"

using namespace srf_viz::qt;
using namespace srf_viz::qt::scene;

namespace {

bool near(double a, double b, double by = 1e-3) { return std::abs(a - b) < by; }

// the eye that every test looks with: 800 x 600, from behind and above
SceneCamera camera_at_origin() {
  SceneCamera camera;
  camera.set_home({0.0, 0.9, 3.0, {0.0F, 0.0F, 0.0F}});
  camera.reset();
  camera.aim({800, 600});
  return camera;
}

ScenePointer pointer(QPointF at, Qt::MouseButton button = Qt::LeftButton, Qt::KeyboardModifiers keys = {}, QPoint by = {}) { return {at, by, button, button, keys}; }
ScenePointer moved(QPointF at, QPoint by) { return {at, by, Qt::NoButton, Qt::LeftButton, {}}; }

}  // namespace

TEST(scene_camera_finds_the_point_under_the_mouse) {
  auto camera = camera_at_origin();
  const auto middle = camera.project({0.0F, 0.0F, 0.0F});
  CHECK(middle && near(middle->x(), 400.0) && near(middle->y(), 300.0));
  const QPoint mouse(520, 410);
  const auto ground = camera.screen_to_plane(mouse, 0.25F);
  CHECK(ground && near(ground->z(), 0.25));
  const auto back = ground ? camera.project(*ground) : std::nullopt;
  CHECK(back && near(back->x(), mouse.x(), 0.05) && near(back->y(), mouse.y(), 0.05));
  CHECK(!camera.project({10.0F, 0.0F, 5.0F}));  // behind the eye
  camera.set_home({0.0, 0.08, 3.0, {0.0F, 0.0F, 0.0F}}), camera.reset(), camera.aim({800, 600});
  CHECK(!camera.screen_to_plane({400, 0}, 0.0F));  // over the horizon
}

TEST(scene_camera_keeps_its_limits_and_goes_home) {
  SceneCamera camera;
  CHECK(camera.follow());
  camera.zoom(-100000);
  CHECK(camera.distance() == 40.0);
  camera.zoom(100000);
  CHECK(camera.distance() == 0.4);
  camera.reset();
  CHECK(camera.follow() && camera.distance() == 2.4);
  camera.set_home({0.0, 0.5, 1.5, {1.0F, 0.0F, 0.0F}});
  camera.reset();
  CHECK(!camera.follow() && camera.distance() == 1.5);
  camera.orbit({0, 100000});  // from straight above there is no way over the top
  camera.aim({100, 100});
  const auto below = camera.screen_to_plane({50, 50}, 0.0F);
  CHECK(below && near(below->x(), 1.0) && near(below->y(), 0.0));
  camera.set_follow(true);
  for (int i = 0; i < 100; ++i) camera.approach({3.0F, 0.0F, 0.0F});
  camera.aim({100, 100});
  const auto followed = camera.project({3.0F, 0.0F, 0.0F});
  CHECK(followed && near(followed->x(), 50.0, 0.1) && near(followed->y(), 50.0, 0.1));
}

TEST(scene_goal_tool_places_turns_and_raises_a_draft) {
  srf_engine::Context context;
  VizModel model(context);
  const auto camera = camera_at_origin();
  GoalTool tool(model, camera);
  int told = 0;
  QObject::connect(&tool, &GoalTool::draft_changed, [&] { ++told; });
  CHECK(!tool.press(pointer({400, 300})));  // not chosen, no goal: the camera gets it
  tool.choose(true);
  CHECK(tool.press(pointer({400, 300})) && tool.goal() && tool.goal()->draft && near(tool.goal()->x, 0.0) && near(tool.goal()->y, 0.0));
  CHECK(tool.move(moved({500, 300}, {100, 0})));
  CHECK(std::abs(tool.goal()->yaw) > 0.5);
  CHECK(tool.release(pointer({500, 300})) && told == 2 && !tool.move(moved({520, 300}, {20, 0})));
  CHECK(!tool.press(pointer({100, 500})));  // a draft stays where it is
  tool.set_goal(GoalMarker{0.0, 0.0, 1.0, 0.0, false});
  const auto mark = camera.project({0.0F, 0.0F, 1.0F});
  CHECK(mark && tool.press(pointer(*mark, Qt::LeftButton, Qt::ShiftModifier)) && tool.goal()->draft);
  tool.move(moved(*mark - QPointF(0, 50), {0, -50}));
  CHECK(near(tool.goal()->z, 1.0 + 50 * 3.0 * 0.0015));
  tool.release(pointer(*mark));
}

TEST(scene_pose_tool_tells_where_and_which_way) {
  const auto camera = camera_at_origin();
  PoseTool tool(camera);
  std::optional<double> yaw;
  int finished = 0;
  QObject::connect(&tool, &PoseTool::posed, [&](double x, double y, double way) { CHECK(near(x, 0.0) && near(y, 0.0)), yaw = way; });
  QObject::connect(&tool, &PoseTool::finished, [&] { ++finished; });
  CHECK(!tool.press(pointer({400, 300})));
  tool.choose(PoseTool::Use::InitialPose);
  CHECK(tool.press(pointer({400, 300})) && tool.move(moved({400, 200}, {0, -100})) && tool.release(pointer({400, 200})));
  CHECK(yaw && near(std::abs(*yaw), 3.1416) && finished == 1);  // away from the eye, that stands at +x
  tool.choose(PoseTool::Use::Waypoints);
  CHECK(tool.press(pointer({400, 300})) && tool.release(pointer({400, 300})) && *yaw == 0.0 && finished == 1);  // a tap has no direction, the next one can come
}

TEST(scene_pick_point_answers_once) {
  srf_engine::Context context;
  VizModel model(context);
  const auto camera = camera_at_origin();
  PickPoint tool(model, camera);
  int dropped = 0;
  std::optional<QPointF> picked;
  tool.ask([&](std::optional<QPointF> at) { dropped += !at; });
  tool.ask([&](std::optional<QPointF> at) { picked = at; });
  CHECK(dropped == 1 && tool.asked());
  CHECK(!tool.press(pointer({400, 300}, Qt::RightButton)) && tool.press(pointer({400, 300})) && !tool.asked());
  CHECK(picked && near(picked->x(), 0.0) && near(picked->y(), 0.0) && !tool.press(pointer({400, 300})));
}

TEST(scene_camera_tool_ends_following_when_it_drags_the_view_away) {
  auto camera = camera_at_origin();
  camera.set_follow(true);
  CameraTool tool(camera);
  int ended = 0;
  QObject::connect(&tool, &CameraTool::follow_ended, [&] { ++ended, camera.set_follow(false); });
  CHECK(!tool.move(moved({410, 300}, {10, 0})));
  CHECK(tool.press(pointer({400, 300})) && tool.move(moved({410, 300}, {10, 0})) && ended == 0);  // around it: it still follows
  tool.cancel();
  CHECK(!tool.move(moved({420, 300}, {10, 0})));
  tool.press(pointer({400, 300}, Qt::LeftButton, Qt::ShiftModifier));
  tool.move(moved({410, 300}, {10, 0})), tool.move(moved({420, 300}, {10, 0}));
  CHECK(ended == 1);
}

TEST(scene_arm_target_is_dragged_by_its_ball_and_let_go) {
  srf_engine::Context context;
  VizModel model(context);
  srf_engine::Node node(context, "pub");
  srf_engine::msgs::TransformStamped base;
  base.header.frame_id = "map", base.child_frame_id = "base_link";
  node.publish("tf_static", srf_engine::msgs::TFMessage{{base}}, srf_engine::QOS_TF_STATIC);
  for (int i = 0; i < 200 && !model.transform_in_fixed("base_link"); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
  const auto camera = camera_at_origin();
  ArmTarget tool(model, camera);
  int dragged = 0, finished = 0;
  QObject::connect(&tool, &ArmTarget::dragged, [&](const srf_engine::msgs::Transform&, bool turned) { dragged += !turned; });
  QObject::connect(&tool, &ArmTarget::drag_finished, [&] { ++finished; });
  ArmPreview preview;
  preview.active = true;
  preview.target = srf_engine::msgs::Transform{};
  tool.set_preview(preview);
  CHECK(!tool.press(pointer({400, 300})));  // only shown
  tool.set_interactive(true);
  CHECK(tool.press(pointer({400, 300})) && dragged == 1);
  CHECK(tool.move(moved({440, 300}, {40, 0})) && dragged == 2 && std::abs(tool.preview().target->translation.y) > 0.05);
  CHECK(!tool.release(pointer({440, 300}, Qt::RightButton)));
  tool.cancel(), tool.cancel();
  CHECK(finished == 1 && !tool.move(moved({700, 300}, {5, 0})));
  node.shutdown();
}
