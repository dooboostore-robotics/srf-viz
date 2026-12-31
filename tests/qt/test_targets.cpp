// Where commands go: to the targets, the reference ★ alone, and never to an App that nobody chose. With Apps over the network, as they come, go and come back
#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_viz/core/drive_channel.hpp"
#include "srf_viz/core/queue_dispatcher.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/qt/viz_model.hpp"
#include "srf_viz/qt/map_view.hpp"
#include "srf_viz/qt/viz_window.hpp"
#include "support/check.hpp"

#include <QApplication>
#include <QDockWidget>
#include <QMouseEvent>
#include <QPushButton>
#include <QSettings>

namespace {

using srf_engine::msgs::Twist;
using Names = std::vector<std::string>;

// An App with a robot: what it was told last
class Robot {
 public:
  Robot(const std::string& name, srf_engine::Context& viewer) : context_(options(name, viewer.peer_network()->port())), node_(context_, "base") {
    node_.subscribe<Twist>("cmd_vel_teleop", [this](const Twist& twist) { speed = twist.linear.x, ++commands; });
    node_.subscribe<srf_engine::msgs::String>("goal", [this](const srf_engine::msgs::String&) { ++goals; });
  }
  ~Robot() { node_.shutdown(); }

  std::atomic<double> speed{-1.0};  // -1: nothing yet
  std::atomic<int> commands{0}, goals{0};

 private:
  static srf_engine::Context::Options options(const std::string& name, std::uint16_t port) {
    srf_engine::Context::Options out;
    out.name = out.network.name = name;
    out.network.announce = false, out.network.security = false;
    out.network.add_server("127.0.0.1", port);
    return out;
  }
  srf_engine::Context context_;
  srf_engine::Node node_;
};

srf_engine::Context::Options viewer() {
  srf_engine::Context::Options out;
  out.name = out.network.name = "viz";
  out.network.host = "127.0.0.1", out.network.announce = false, out.network.security = false;
  return out;
}

void rest(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

template <class Pred>
bool until(Pred pred) {
  for (int i = 0; i < 250; ++i, rest(20))
    if (pred()) return true;
  return pred();
}

struct Screen {
  srf_engine::Context context{viewer()};
  srf_viz::qt::VizModel model{context};

  bool attached(std::size_t count) {  // so many now, and the window looked at them
    const bool all = until([&] { return model.robots().size() == count; });
    model.ensure_targets();
    return all;
  }
  bool drives(const Robot& robot, double speed) {
    return until([&] { return model.publish_cmd_vel(speed, 0.0), robot.speed == speed; });
  }
  bool reachable(const Robot& robot, const std::string& name) {  // the way to it is open: from here on, what does not come was not sent
    const int before = robot.goals;
    return until([&] { return model.node().publish("goal", srf_engine::msgs::String{""}, srf_engine::QOS_DEFAULT, srf_engine::net::app_named(name)), robot.goals > before; });
  }
};

}  // namespace

TEST(targets_get_the_commands_and_one_left_out_is_stopped) {
  Screen screen;
  auto& model = screen.model;
  model.publish_cmd_vel(0.1, 0.0);  // nobody is there
  Robot a("a", screen.context);
  CHECK(until([&] { return model.robots().size() == 1; }) && screen.reachable(a, "a"));
  model.publish_cmd_vel(0.1, 0.0);  // it is there, but the window did not look yet
  rest(200);
  CHECK(a.commands == 0);
  CHECK(screen.attached(1) && model.targets() == Names{"a"} && model.focus_robot() == "a");  // the first one by itself
  CHECK(screen.drives(a, 0.2));

  Robot b("b", screen.context);
  CHECK(screen.attached(2) && screen.reachable(b, "b") && model.targets() == Names{"a"});
  CHECK(screen.drives(a, 0.3) && b.commands == 0);

  model.set_focus_robot("b");  // ★ to one that is no target: a target too, and the one before stays
  CHECK(model.targets() == Names({"a", "b"}) && model.focus_robot() == "b");
  CHECK(screen.drives(b, 0.4) && screen.drives(a, 0.5) && screen.drives(b, 0.5));
  const int a_goals = a.goals, b_goals = b.goals;
  model.node().publish("goal", srf_engine::msgs::String{""});  // what is for one robot is for ★
  CHECK(until([&] { return b.goals > b_goals; }) && a.goals == a_goals);

  model.set_targeted("a", false);
  CHECK(until([&] { return a.speed == 0.0; }));  // left out: it stands
  const int stopped = a.commands;
  CHECK(screen.drives(b, 0.6) && a.commands == stopped);

  model.select_all_targets();
  CHECK(screen.drives(a, 0.7) && screen.drives(b, 0.7) && model.focus_robot() == "b");
  model.select_no_targets();
  CHECK(model.targets() == Names{"b"} && until([&] { return a.speed == 0.0; }) && b.speed == 0.7);

  model.select_all_targets(), model.set_targeted("b", false);  // ★ itself is left out: the other is ★
  CHECK(model.focus_robot() == "a" && until([&] { return b.speed == 0.0; }) && screen.drives(a, 0.8) && b.speed == 0.0);
}

TEST(targets_stay_as_they_were_when_an_app_comes_back) {
  Screen screen;
  auto& model = screen.model;
  auto a = std::make_unique<Robot>("a", screen.context), b = std::make_unique<Robot>("b", screen.context);
  CHECK(screen.attached(2) && model.targets().size() == 1);
  model.set_focus_robot("b"), model.set_targeted("a", false);
  CHECK(screen.drives(*b, 0.2));

  a.reset();  // not chosen: it does not become a target by coming back
  CHECK(screen.attached(1));
  a = std::make_unique<Robot>("a", screen.context);
  CHECK(screen.attached(2) && screen.reachable(*a, "a"));
  CHECK(model.targets() == Names{"b"} && screen.drives(*b, 0.3) && a->commands == 0);

  b.reset();  // chosen: nobody takes its place while it is away, and it is driven again
  CHECK(screen.attached(1));
  CHECK(model.targets() == Names{"b"} && model.focus_robot() == "b");
  model.publish_cmd_vel(0.4, 0.0);
  rest(200);
  CHECK(a->commands == 0);
  b = std::make_unique<Robot>("b", screen.context);
  CHECK(screen.attached(2) && model.targets() == Names{"b"} && model.focus_robot() == "b" && screen.drives(*b, 0.5) && a->commands == 0);
}

TEST(targets_of_the_last_time_come_back_with_their_apps) {
  Screen screen;
  auto& model = screen.model;
  model.prefer_targets({"b", "c"}, "c");
  Robot a("a", screen.context);
  CHECK(screen.attached(1) && model.targets() == Names{"a"} && screen.reachable(a, "a"));  // none of them is there
  Robot b("b", screen.context);
  CHECK(screen.attached(2) && model.targets() == Names{"b"} && model.focus_robot() == "b");  // nobody chose a: it goes
  Robot c("c", screen.context);
  CHECK(screen.attached(3) && model.targets() == Names({"b", "c"}) && model.focus_robot() == "c");
  CHECK(screen.drives(c, 0.3) && screen.drives(b, 0.4) && a.commands == 0);  // and was not held up: nobody drove it from here
}

TEST(targets_an_app_that_was_driven_stays) {
  Screen screen;
  auto& model = screen.model;
  model.prefer_targets({"b"}, "b");
  Robot a("a", screen.context);
  CHECK(screen.attached(1) && screen.drives(a, 0.2));
  Robot b("b", screen.context);
  CHECK(screen.attached(2) && screen.reachable(b, "b"));
  CHECK(model.targets() == Names{"a"} && model.focus_robot() == "a" && screen.drives(a, 0.3) && b.commands == 0);
}

namespace {
void press(QWidget& widget) {
  const QPointF at(widget.rect().center());
  for (const auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
    QMouseEvent event(type, at, widget.mapToGlobal(at), Qt::LeftButton, type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&widget, &event);
  }
}
}  // namespace

// Sent somewhere by a panel, then the App of the last time comes: the cancel must still reach the one that moves
TEST(targets_one_that_got_a_goal_stays_and_gets_the_cancel) {
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  for (const std::string where : {"panel", "map", "header"}) {
    for (const char* key : {"targets", "target_reference"}) QSettings("srf", "viz").setValue(key, "b");
    srf_engine::Context context(viewer());
    srf_viz::qt::VizWindow window(context);
    auto& model = window.model();
    auto* dock = new QDockWidget("Navigation");
    auto* go = new QPushButton("go");
    dock->setWidget(go);
    window.add_dock(dock, Qt::RightDockWidgetArea);
    QObject::connect(go, &QPushButton::clicked, [&] { model.node().publish("goal", srf_engine::msgs::String{""}); });
    window.show();
    const auto attached = [&](std::size_t count) { return until([&] { return model.ensure_targets(), model.robots().size() == count && model.robot_rows().size() == count; }); };
    const auto cancel = [&] {
      for (const auto& robot : model.target_filters()) {
        const srf_engine::net::detail::PublishTargetScope scope(robot);
        model.node().publish("goal", srf_engine::msgs::String{""});
      }
    };
    auto a = std::make_unique<Robot>("a", context);
    CHECK(attached(1) && model.targets() == Names{"a"});
    CHECK(until([&] { return cancel(), a->goals > 0; }));  // the way to it is open
    rest(100);
    const int before = a->goals;
    press(where == "panel" ? *static_cast<QWidget*>(go) : where == "map" ? static_cast<QWidget&>(window.map_view()) : *window.menuWidget());
    CHECK(where != "panel" || until([&] { return a->goals > before; }));
    auto b = std::make_unique<Robot>("b", context);
    CHECK(attached(2));
    CHECK(model.targets() == Names{where == "header" ? "b" : "a"});  // nobody used a: it goes
    const int sent = a->goals;
    if (where != "header") CHECK(until([&] { return cancel(), a->goals > sent; }) && b->goals == 0);
  }
  for (const char* key : {"targets", "target_reference"}) QSettings("srf", "viz").remove(key);
}

TEST(targets_one_left_out_by_hand_is_stopped_even_when_never_driven) {
  Screen screen;
  Robot a("a", screen.context), b("b", screen.context);
  CHECK(screen.attached(2) && screen.reachable(a, "a") && screen.reachable(b, "b"));
  screen.model.select_all_targets(), screen.model.set_targeted("a", false);
  CHECK(until([&] { return a.speed == 0.0; }) && a.commands == 1);
}

TEST(targets_one_that_leaves_while_it_is_driven_is_stopped) {
  srf_engine::Context context(viewer());
  srf_viz::core::QueueDispatcher dispatcher;
  srf_viz::core::Robots robots(context, dispatcher);
  srf_engine::Node node(context, "screen");
  srf_viz::core::DriveChannel drive(node, robots);
  Robot a("a", context);
  robots.prefer({"b"}, "b");
  robots.seen("a"), dispatcher.drain();
  robots.seen("b");  // heard, but the screen does not know yet: the command still goes to a
  Twist twist;
  twist.linear.x = 0.2;
  CHECK(until([&] { return drive.send(twist), a.speed == 0.2; }));
  dispatcher.drain();
  CHECK(until([&] { return a.speed == 0.0; }));
  node.shutdown();
}

TEST(targets_of_the_last_time_do_not_join_what_was_chosen_by_hand) {
  Screen screen;
  auto& model = screen.model;
  model.prefer_targets({"c"}, "c");
  Robot a("a", screen.context);
  CHECK(screen.attached(1));
  model.set_focus_robot("a");
  Robot c("c", screen.context);
  CHECK(screen.attached(2) && model.focus_robot() == "a" && !model.targeted("c"));
}
