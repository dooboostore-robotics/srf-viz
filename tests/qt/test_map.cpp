// The camera and the tools of the 2D view, without a widget; and that a view sends no robot anywhere by a drag that did not end as it began
#include <QApplication>
#include <QFocusEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QObject>
#include <QTabWidget>

#include <cmath>
#include <memory>
#include <optional>

#include "map/map_camera.hpp"
#include "map/tools/camera_tool.hpp"
#include "map/tools/pick_point.hpp"
#include "map/tools/pose_tool.hpp"
#include "srf_engine/context.hpp"
#include "srf_viz/qt/map_view.hpp"
#include "srf_viz/qt/scene_view.hpp"
#include "srf_viz/qt/viz_model.hpp"
#include "support/check.hpp"

using namespace srf_viz::qt;
using namespace srf_viz::qt::map;
using srf_viz::qt::drawing::Pointer;

namespace {

bool near(const QPointF& a, const QPointF& b) { return std::hypot(a.x() - b.x(), a.y() - b.y()) < 1e-6; }

MapCamera::Grid grid(unsigned width, unsigned height, double x, double y) {
  auto map = std::make_shared<srf_engine::msgs::OccupancyGrid>();
  map->info.width = width, map->info.height = height, map->info.resolution = 0.5F;
  map->info.origin.position.x = x, map->info.origin.position.y = y;
  return map;
}

// 100 px a metre, the origin at (400, 300)
MapCamera camera_at_origin() {
  MapCamera camera;
  camera.aim({832, 632}, true);
  camera.show(grid(16, 12, -4.0, -3.0));
  camera.aim({800, 600}, true);
  camera.pan({-16, -16});
  return camera;
}

Pointer pointer(QPointF at, Qt::MouseButton button = Qt::LeftButton, Qt::MouseButtons others = {}) { return {at, {}, button, others | button, {}}; }
Pointer moved(QPointF at, QPoint by = {}) { return {at, by, Qt::NoButton, Qt::LeftButton, {}}; }

}  // namespace

TEST(map_camera_fits_the_first_map_and_keeps_the_point_under_the_mouse) {
  MapCamera camera;
  camera.aim({800, 600}, true);
  camera.show(nullptr);
  CHECK(!camera.has_map() && !camera.fitted() && near(camera.to_screen(0, 0), {400, 300}));
  camera = camera_at_origin();
  CHECK(camera.fitted() && camera.scale() == 100.0 && near(camera.to_screen(0, 0), {400, 300}) && near(camera.to_screen(1, 1), {500, 200}));
  const QPointF mouse(120, 80), under = camera.to_map(mouse);
  camera.zoom(mouse, 240);
  CHECK(camera.scale() > 100.0 && near(camera.to_map(mouse), under));
  camera.zoom(mouse, 100000);
  CHECK(camera.scale() == 800.0);
  camera.zoom(mouse, -100000);
  CHECK(camera.scale() == 1.0);
  for (int i = 0; i < 200; ++i) camera.approach(2.0, 1.0);
  CHECK(near(camera.to_screen(2, 1), {400, 300}));
  camera.show(grid(20, 20, -5.0, -5.0));  // a map that grew is not fitted again
  CHECK(camera.scale() == 1.0);
}

TEST(map_camera_fits_again_what_was_fitted_while_hidden) {
  MapCamera camera;
  camera.aim({100, 30}, false);
  camera.show(grid(16, 12, 0.0, 0.0));
  CHECK(!camera.fitted() && camera.scale() == 20.0);
}

TEST(map_pose_tool_ends_with_the_button_that_began_it) {
  const auto camera = camera_at_origin();
  PoseTool tool(camera);
  std::optional<double> yaw;
  int posed = 0, finished = 0;
  QObject::connect(&tool, &PoseTool::posed, [&](double x, double y, double way) { CHECK(near({x, y}, {0, 0})), yaw = way, ++posed; });
  QObject::connect(&tool, &PoseTool::finished, [&] { ++finished; });
  CHECK(!tool.press(pointer({400, 300})));
  tool.choose(PoseTool::Use::Goal);
  CHECK(!tool.press(pointer({400, 300}, Qt::LeftButton, Qt::MiddleButton)));  // the map is being dragged
  CHECK(tool.press(pointer({400, 300})) && tool.move(moved({400, 200})));
  CHECK(tool.press(pointer({400, 200}, Qt::RightButton, Qt::LeftButton)) && tool.release(pointer({400, 200}, Qt::RightButton)) && posed == 0 && tool.dragging());
  CHECK(tool.release(pointer({400, 200})) && posed == 1 && finished == 1 && std::abs(*yaw - M_PI / 2) < 1e-9);
  tool.press(pointer({100, 100}));  // its release never came
  CHECK(!tool.press(pointer({400, 300}, Qt::LeftButton, Qt::MiddleButton)) && !tool.release(pointer({400, 200})) && posed == 1);
  tool.press(pointer({100, 100})), tool.cancel();
  CHECK(!tool.release(pointer({400, 200})) && posed == 1);
  tool.choose(PoseTool::Use::Waypoints);
  CHECK(tool.press(pointer({400, 300})) && tool.release(pointer({400, 300})) && *yaw == 0.0 && posed == 2 && finished == 1);  // a tap has no direction, the next one can come
}

TEST(map_pick_point_waits_for_a_map_and_answers_once) {
  const auto camera = camera_at_origin();
  const MapCamera nowhere;
  int dropped = 0;
  std::optional<QPointF> picked;
  PickPoint blind(nowhere), tool(camera);
  blind.ask([](std::optional<QPointF>) {});
  CHECK(!blind.press(pointer({400, 300})) && blind.asked());
  tool.ask([&](std::optional<QPointF> at) { dropped += !at; });
  tool.ask([&](std::optional<QPointF> at) { picked = at; });
  CHECK(dropped == 1 && !tool.press(pointer({500, 300}, Qt::RightButton)) && tool.press(pointer({500, 300})) && !tool.asked());
  CHECK(picked && near(*picked, {1, 0}) && !tool.press(pointer({500, 300})));
}

TEST(map_camera_tool_drags_with_one_button_and_ends_following) {
  auto camera = camera_at_origin();
  CameraTool tool(camera);
  int ended = 0;
  QObject::connect(&tool, &CameraTool::follow_ended, [&] { ++ended, camera.set_follow(false); });
  CHECK(!tool.press(pointer({400, 300}, Qt::RightButton)) && !tool.move(moved({410, 300}, {10, 0})));
  CHECK(tool.press(pointer({400, 300}, Qt::MiddleButton)) && ended == 0);
  CHECK(tool.move(moved({410, 300}, {10, 0})) && tool.move(moved({420, 305}, {10, 5})) && ended == 1 && near(camera.to_screen(0, 0), {420, 305}));
  CHECK(tool.release(pointer({420, 305}, Qt::LeftButton)) && tool.dragging() && tool.release(pointer({420, 305}, Qt::MiddleButton)) && !tool.dragging());
}

// The goal of a robot goes out when it is posed: only a drag that ends as it began may do that
template <class View>
void sends_only_what_its_own_button_ends() {
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  srf_engine::Context context;
  VizModel model(context);
  QTabWidget tabs;
  auto* view = new View(model);
  tabs.addTab(view, "view"), tabs.addTab(new QWidget(), "other");
  tabs.resize(600, 500), tabs.show(), view->grab();
  int posed = 0;
  QObject::connect(view, &View::tool_pose, [&] { ++posed; });
  const auto mouse = [&](QEvent::Type type, Qt::MouseButton button, Qt::MouseButtons held) {
    const QPointF at(200, 300);
    QMouseEvent event(type, at, view->mapToGlobal(at), button, held, Qt::NoModifier);
    QApplication::sendEvent(view, &event);
  };
  const auto press = [&] { mouse(QEvent::MouseButtonPress, Qt::LeftButton, Qt::LeftButton); };
  const auto begin = [&] { posed = 0, view->set_tool("initialpose"), press(); };
  const auto release = [&] { mouse(QEvent::MouseButtonRelease, Qt::LeftButton, {}); };

  begin();
  mouse(QEvent::MouseButtonPress, Qt::RightButton, Qt::LeftButton | Qt::RightButton), mouse(QEvent::MouseButtonRelease, Qt::RightButton, Qt::LeftButton);
  CHECK(posed == 0);
  release();

  begin();
  QFocusEvent lost(QEvent::FocusOut, Qt::ActiveWindowFocusReason);
  QApplication::sendEvent(view, &lost), release();
  CHECK(posed == 0);

  begin(), view->clearFocus(), press();  // as in a window that is not the active one: hiding it takes no focus away
  tabs.setCurrentIndex(1), release();
  CHECK(posed == 0);
  tabs.setCurrentIndex(0);

  begin(), view->clearFocus(), press();
  tabs.hide(), release();
  CHECK(posed == 0 && view->tool() == "initialpose");  // it can be drawn again
  tabs.show(), press(), release();
  CHECK(posed == 1 && view->tool().empty());
}

TEST(map_view_sends_only_what_its_own_button_ends) { sends_only_what_its_own_button_ends<MapView2D>(); }

TEST(scene_view_sends_only_what_its_own_button_ends) { sends_only_what_its_own_button_ends<SceneView>(); }

TEST(map_view_gives_up_a_drag_with_esc) {
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  srf_engine::Context context;
  VizModel model(context);
  MapView2D view(model);
  view.resize(400, 300), view.show();
  int posed = 0;
  QObject::connect(&view, &MapView2D::tool_pose, [&] { ++posed; });
  const auto mouse = [&](QEvent::Type type, Qt::MouseButtons held) {
    QMouseEvent event(type, {200, 150}, view.mapToGlobal(QPointF(200, 150)), Qt::LeftButton, held, Qt::NoModifier);
    QApplication::sendEvent(&view, &event);
  };
  const auto esc = [&] {
    QKeyEvent event(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(&view, &event);
    return event.isAccepted();
  };
  for (const char* tool : {"goal", ""}) {  // a goal, then the map itself
    view.set_tool(tool);
    mouse(QEvent::MouseButtonPress, Qt::LeftButton);
    CHECK(esc() && view.isVisible() && view.cursor().shape() == Qt::ArrowCursor && view.tool() == tool);
    CHECK(!esc());  // nothing is dragged: the window gets it
    mouse(QEvent::MouseButtonRelease, {});
    CHECK(posed == 0);
  }
}
