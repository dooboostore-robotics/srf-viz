// The eye and the tools of the 3D scene, without a widget
#include <QApplication>
#include <QFocusEvent>
#include <QImage>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QObject>
#include <QPainter>

#include <chrono>
#include <cmath>
#include <optional>
#include <string>
#include <thread>

#include "scene/layers/joint_axes_layer.hpp"
#include "scene/layers/waypoints_layer.hpp"
#include "scene/scene_brush.hpp"
#include "scene/scene_camera.hpp"
#include "scene/scene_displays.hpp"
#include "scene/tools/arm_target.hpp"
#include "scene/tools/camera_tool.hpp"
#include "scene/tools/goal_tool.hpp"
#include "scene/tools/pick_point.hpp"
#include "scene/tools/pose_tool.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/node.hpp"
#include "srf_viz/qt/scene_view.hpp"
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

// the direction from one place on the screen to another, on the plane at this height
double heading(const SceneCamera& camera, QPoint from, QPoint to, float height) {
  const auto a = camera.screen_to_plane(from, height), b = camera.screen_to_plane(to, height);
  return a && b ? std::atan2(static_cast<double>(b->y() - a->y()), static_cast<double>(b->x() - a->x())) : std::nan("");
}

template <class Paint>
QImage picture(const SceneCamera& camera, Paint&& paint) {
  QImage image(800, 600, QImage::Format_ARGB32_Premultiplied);
  image.fill(Qt::black);
  QPainter painter(&image);
  painter.setRenderHint(QPainter::Antialiasing, true);
  paint(SceneBrush(painter, camera));
  return image;
}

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
  CHECK(near(tool.goal()->yaw, heading(camera, {400, 300}, {500, 300}, 0.0F)));  // on the floor, where it was pressed
  tool.move(moved({440, 380}, {-60, 80}));
  CHECK(near(tool.goal()->yaw, heading(camera, {400, 300}, {440, 380}, 0.0F)));
  CHECK(tool.release(pointer({500, 300})) && told == 2 && !tool.move(moved({520, 300}, {20, 0})));
  CHECK(!tool.press(pointer({100, 500})));  // a draft stays where it is
  tool.set_goal(GoalMarker{0.0, 0.0, 1.0, 0.0, false});
  const auto mark = camera.project({0.0F, 0.0F, 1.0F});
  CHECK(mark && tool.press(pointer(*mark, Qt::LeftButton, Qt::ShiftModifier)) && tool.goal()->draft);
  tool.move(moved(*mark - QPointF(0, 50), {0, -50}));
  CHECK(near(tool.goal()->z, 1.0 + 50 * 3.0 * 0.0015));
  tool.release(pointer(*mark));
}

TEST(scene_goal_tool_turns_a_mark_on_the_plane_it_is_drawn_on) {
  srf_engine::Context context;
  VizModel model(context);
  const auto camera = camera_at_origin();
  GoalTool tool(model, camera);
  for (const float height : {0.0F, 1.0F}) {
    const GoalMarker goal{0.0, 0.0, static_cast<double>(height), 0.0, true};
    const auto drawn = static_cast<float>(goal.drawn_height());
    const auto mark = camera.project({0.0F, 0.0F, drawn});
    tool.set_goal(goal);
    CHECK(mark && tool.press(pointer(*mark, Qt::LeftButton, Qt::ControlModifier)));
    const QPointF to = *mark + QPointF(90, 40);
    CHECK(tool.move(moved(to, {90, 40})));
    CHECK(near(tool.goal()->yaw, heading(camera, mark->toPoint(), to.toPoint(), drawn), 0.02) && near(tool.goal()->z, goal.z));
    tool.release(pointer(to));
  }
}

TEST(scene_goal_tool_ends_with_its_own_button_only) {
  srf_engine::Context context;
  VizModel model(context);
  const auto camera = camera_at_origin();
  GoalTool tool(model, camera);
  tool.choose(true);
  tool.press(pointer({400, 300}));
  CHECK(!tool.release(pointer({400, 300}, Qt::RightButton)));  // it is the camera's
  CHECK(tool.move(moved({500, 300}, {100, 0})) && tool.goal()->yaw != 0.0);
  CHECK(tool.release(pointer({500, 300})) && !tool.move(moved({520, 300}, {20, 0})));
}

TEST(scene_goal_tool_cancelled_puts_the_goal_back) {
  srf_engine::Context context;
  VizModel model(context);
  const auto camera = camera_at_origin();
  GoalTool tool(model, camera);
  int told = 0;
  QObject::connect(&tool, &GoalTool::draft_changed, [&] { ++told; });
  tool.choose(true);
  tool.press(pointer({400, 300})), tool.move(moved({500, 300}, {100, 0}));
  tool.cancel();
  CHECK(!tool.goal() && told == 2);  // there was none
  CHECK(!tool.move(moved({520, 300}, {20, 0})) && !tool.release(pointer({520, 300})));
  tool.set_goal(GoalMarker{0.0, 0.0, 1.0, 0.3, false});  // one that was sent
  const auto mark = camera.project({0.0F, 0.0F, 1.0F});
  for (const auto keys : {Qt::NoModifier, Qt::ShiftModifier, Qt::ControlModifier}) {
    CHECK(mark && tool.press(pointer(*mark, Qt::LeftButton, keys)) && tool.move(moved(*mark + QPointF(80, 40), {80, 40})));
    tool.cancel();
    const auto& goal = tool.goal();
    CHECK(goal && !goal->draft && goal->x == 0.0 && goal->y == 0.0 && goal->z == 1.0 && goal->yaw == 0.3);
  }
  tool.press(pointer(*mark)), tool.release(pointer(*mark));
  told = 0;
  tool.cancel();  // nothing is dragged: a draft stays
  CHECK(tool.goal() && tool.goal()->draft && told == 0);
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

TEST(scene_pose_tool_tells_nothing_for_another_button_or_when_cancelled) {
  const auto camera = camera_at_origin();
  for (const auto use : {PoseTool::Use::InitialPose, PoseTool::Use::Waypoints}) {
    PoseTool tool(camera);
    int posed = 0, finished = 0;
    QObject::connect(&tool, &PoseTool::posed, [&] { ++posed; });
    QObject::connect(&tool, &PoseTool::finished, [&] { ++finished; });
    tool.choose(use);
    tool.press(pointer({400, 300})), tool.move(moved({400, 200}, {0, -100}));
    CHECK(!tool.release(pointer({400, 200}, Qt::RightButton)) && posed == 0 && finished == 0);
    tool.cancel();
    CHECK(!tool.move(moved({400, 180}, {0, -20})) && !tool.release(pointer({400, 180})) && posed == 0 && finished == 0);
    CHECK(tool.press(pointer({400, 300})) && tool.release(pointer({400, 200})) && posed == 1);  // it is still chosen
  }
}

TEST(scene_view_sends_no_pose_when_it_loses_the_keyboard_or_another_button_goes_up) {
  int argc = 1;
  char name[] = "scene";
  char* argv[] = {name, nullptr};
  QApplication app(argc, argv);
  srf_engine::Context context;
  VizModel model(context);
  SceneView view(model);
  view.resize(800, 600);
  view.grab();  // the eye is where the picture was painted from
  int posed = 0;
  QObject::connect(&view, &SceneView::tool_pose, [&] { ++posed; });
  const auto mouse = [&](QEvent::Type type, QPointF at, Qt::MouseButton button, Qt::MouseButtons held) {
    QMouseEvent event(type, at, view.mapToGlobal(at), button, held, Qt::NoModifier);
    QApplication::sendEvent(&view, &event);
  };
  const auto lose_keyboard = [&] {
    QFocusEvent event(QEvent::FocusOut, Qt::ActiveWindowFocusReason);
    QApplication::sendEvent(&view, &event);
  };
  view.set_tool("initialpose");
  mouse(QEvent::MouseButtonPress, {400, 400}, Qt::LeftButton, Qt::LeftButton);
  mouse(QEvent::MouseButtonPress, {400, 400}, Qt::RightButton, Qt::LeftButton | Qt::RightButton);
  mouse(QEvent::MouseButtonRelease, {400, 400}, Qt::RightButton, Qt::LeftButton);
  CHECK(posed == 0 && view.tool() == "initialpose");
  lose_keyboard();
  mouse(QEvent::MouseButtonRelease, {400, 350}, Qt::LeftButton, Qt::NoButton);
  CHECK(posed == 0 && view.tool() == "initialpose");
  view.set_tool("goal");
  mouse(QEvent::MouseButtonPress, {400, 400}, Qt::LeftButton, Qt::LeftButton);
  CHECK(view.goal());
  lose_keyboard();
  CHECK(!view.goal());
  view.set_tool("initialpose");
  mouse(QEvent::MouseButtonPress, {400, 400}, Qt::LeftButton, Qt::LeftButton);
  mouse(QEvent::MouseButtonRelease, {400, 350}, Qt::LeftButton, Qt::NoButton);
  CHECK(posed == 1 && view.tool().empty());
}

TEST(scene_view_keys_during_a_drag_send_nothing_and_leave_the_window_open) {
  int argc = 1;
  char name[] = "scene";
  char* argv[] = {name, nullptr};
  QApplication app(argc, argv);
  srf_engine::Context context;
  VizModel model(context);
  SceneView view(model);
  view.resize(800, 600);
  view.show();
  view.grab();
  int posed = 0, sent = 0;
  QObject::connect(&view, &SceneView::tool_pose, [&] { ++posed; });
  QObject::connect(&view, &SceneView::goal_send_requested, [&] { ++sent; });
  const auto mouse = [&](QEvent::Type type, QPointF at, Qt::MouseButton button, Qt::MouseButtons held) {
    QMouseEvent event(type, at, view.mapToGlobal(at), button, held, Qt::NoModifier);
    QApplication::sendEvent(&view, &event);
  };
  const auto key = [&](Qt::Key code) {
    QKeyEvent event(QEvent::KeyPress, code, Qt::NoModifier);
    QApplication::sendEvent(&view, &event);
  };
  const auto press = [&](const char* tool) {
    view.set_tool(tool);
    mouse(QEvent::MouseButtonPress, {400, 400}, Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseMove, {480, 400}, Qt::NoButton, Qt::LeftButton);
  };
  const auto let = [&] { mouse(QEvent::MouseButtonRelease, {480, 400}, Qt::LeftButton, Qt::NoButton); };
  press("goal");
  key(Qt::Key_Return), key(Qt::Key_Enter);
  CHECK(sent == 0 && view.goal() && view.goal()->draft);
  key(Qt::Key_Escape);
  CHECK(!view.goal() && view.isVisible());
  let();
  CHECK(!view.goal());
  press("goal"), let(), key(Qt::Key_Return);
  CHECK(sent == 1);
  view.set_tool("");
  mouse(QEvent::MouseButtonPress, {100, 500}, Qt::LeftButton, Qt::LeftButton);  // around the scene: the goal stands still
  key(Qt::Key_Return);
  mouse(QEvent::MouseButtonRelease, {100, 500}, Qt::LeftButton, Qt::NoButton);
  CHECK(sent == 2);
  view.set_goal(std::nullopt);
  press("goal");  // its release never comes
  view.set_tool("");
  mouse(QEvent::MouseButtonPress, {100, 500}, Qt::LeftButton, Qt::LeftButton);
  CHECK(!view.goal());
  mouse(QEvent::MouseButtonRelease, {100, 500}, Qt::LeftButton, Qt::NoButton);
  press("initialpose"), key(Qt::Key_Escape), let();
  CHECK(posed == 0 && view.isVisible() && view.tool() == "initialpose");
  press(""), key(Qt::Key_Escape);  // around the scene
  const bool open = view.isVisible();
  let();
  CHECK(open);
  key(Qt::Key_Escape);  // nothing is dragged
  CHECK(!view.isVisible());
}

TEST(scene_pose_tool_draws_its_head_at_the_end) {
  const auto camera = camera_at_origin();
  PoseTool tool(camera);
  tool.choose(PoseTool::Use::InitialPose);
  tool.press(pointer({400, 300})), tool.move(moved({700, 300}, {300, 0}));
  const auto image = picture(camera, [&](const SceneBrush& brush) { tool.draw(brush); });
  const auto end = camera.screen_to_plane({700, 300}, 0.0F);
  const auto tip = end ? camera.project(*end + QVector3D(0.0F, 0.0F, 0.03F)) : std::nullopt;
  CHECK(tip.has_value());
  const auto lit = [&](double x, double y) { return qGreen(image.pixel(static_cast<int>(x), static_cast<int>(y))) > 120; };
  for (const int side : {-3, 3}) CHECK(tip && lit(tip->x() - 8.5, tip->y() + side) && !lit(tip->x() - 40.0, tip->y() + side));
}

TEST(scene_waypoints_have_an_edge_of_their_own) {
  int argc = 1;
  char name[] = "scene";
  char* argv[] = {name, nullptr};
  QApplication app(argc, argv);
  srf_engine::Context context;
  VizModel model(context);
  const auto camera = camera_at_origin();
  WaypointsLayer layer(model);
  layer.set_waypoints({{0.0, 0.0, 0.0}});
  const auto after = [&](const QPen& pen) {
    return picture(camera, [&](const SceneBrush& brush) { brush.painter().setPen(pen), layer.paint(brush, {}); });
  };
  CHECK(after(QPen(Qt::red, 5.0)) == after(QPen(Qt::blue, 1.0)));
}

TEST(scene_joint_axes_are_of_the_joints_of_the_urdf) {
  srf_engine::Context context;
  VizModel model(context);
  srf_engine::Node node(context, "pub");
  srf_engine::msgs::String description;
  description.data = R"(<robot name="r"><link name="base_link"/><link name="upper"/><link name="lamp"/>
    <joint name="shoulder" type="revolute"><parent link="base_link"/><child link="upper"/><axis xyz="0 1 0"/><limit lower="-1" upper="1" effort="1" velocity="1"/></joint>
    <joint name="screw" type="fixed"><parent link="base_link"/><child link="lamp"/></joint></robot>)";
  node.publish("robot_description", description, srf_engine::QOS_LATCHED);
  srf_engine::msgs::TransformStamped upper, lamp;
  upper.header.frame_id = lamp.header.frame_id = "map", upper.child_frame_id = "upper", lamp.child_frame_id = "lamp";
  lamp.transform.translation.x = 0.5;
  node.publish("tf_static", srf_engine::msgs::TFMessage{{upper, lamp}}, srf_engine::QOS_TF_STATIC);
  for (int i = 0; i < 200 && !(model.transform_in_fixed("lamp") && model.robot_description()); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
  const auto camera = camera_at_origin();
  SceneDisplays displays;
  displays.set("joint_axes", true);
  JointAxesLayer layer(model, displays);
  const auto image = picture(camera, [&](const SceneBrush& brush) { layer.paint(brush, {model.focus_robot()}); });
  const auto lit = [&](const QVector3D& at) {
    const auto point = camera.project(at);
    return point && qRed(image.pixel(point->toPoint())) > 120;
  };
  CHECK(lit({0.0F, 0.025F, 0.0F}) && !lit({0.03F, 0.0F, 0.0F}) && !lit({0.0F, 0.0F, 0.03F}));  // only the axis that it turns about
  CHECK(!lit({0.5F, 0.025F, 0.0F}) && !lit({0.525F, 0.0F, 0.0F}));                              // the lamp does not turn
  node.shutdown();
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
  tool.release(pointer({420, 300}));
}

TEST(scene_camera_tool_ends_with_the_button_it_began_with) {
  auto camera = camera_at_origin();
  CameraTool tool(camera);
  for (const auto& [mine, other] : {std::pair{Qt::LeftButton, Qt::RightButton}, std::pair{Qt::RightButton, Qt::LeftButton}}) {
    tool.press(pointer({400, 300}, mine)), tool.press(pointer({400, 300}, other));
    tool.release(pointer({400, 300}, other));
    CHECK(tool.move(moved({410, 300}, {10, 0})));
    tool.release(pointer({410, 300}, mine));
    CHECK(!tool.move(moved({420, 300}, {10, 0})));
  }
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
  tool.release(pointer({440, 300}));
  CHECK(finished == 1);
  const auto before = tool.preview().target->translation;
  tool.press(pointer({440, 300})), tool.move(moved({480, 320}, {40, 20}));
  CHECK(tool.preview().target->translation.y != before.y);
  tool.cancel(), tool.cancel();
  const auto after = tool.preview().target->translation;
  CHECK(finished == 1 && after.x == before.x && after.y == before.y && after.z == before.z);  // where it was before the drag, and it was not let go there
  CHECK(!tool.move(moved({700, 300}, {5, 0})) && !tool.release(pointer({700, 300})));
  node.shutdown();
}
