// Qt 뷰어 순수 논리 시험: 토픽 창 글 (echo_text) · VizModel 토픽 구독 끄기 / 켜기 · 가운데 보기 탭 닫기 / "+ ▾" 다시 열기 (offscreen).
#include <QPainter>
#include <QDoubleSpinBox>
#include <QMatrix4x4>
#include <QSlider>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>
#include <QTextBrowser>
#include <QTreeWidget>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <thread>
#include <tuple>

#include "srf_engine/app.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/net/net_peer.hpp"
#include "srf_engine/node.hpp"
#include "srf_engine/util/i18n/language.hpp"
#include "srf_viz/qt/background.hpp"
#include "srf_viz/qt/plugins/registry.hpp"
#include "srf_viz/qt/map_view.hpp"
#include "srf_viz/qt/point_cloud_layer.hpp"
#include "srf_viz/qt/point_style.hpp"
#include "srf_viz/qt/scene_canvas.hpp"
#include "srf_viz/qt/robot_mesh.hpp"
#include "srf_viz/qt/robot_model.hpp"
#include "srf_viz/qt/scene_view.hpp"
#include "srf_viz/qt/picture.hpp"
#include "srf_viz/qt/tool_line.hpp"
#include "srf_viz/qt/topic_dialog.hpp"
#include "srf_viz/qt/topic_echo.hpp"
#include "srf_viz/qt/topic_picker.hpp"
#include "srf_viz/qt/viz_model.hpp"
#include "srf_viz/qt/viz_cli.hpp"
#include "srf_viz/qt/viz_window.hpp"
#include "qt/window/target_memory.hpp"
#include "srf_viz/qt/translator.hpp"
#include "qt/app_topics/app_topics_box.hpp"
#include "qt/app_topics/topic_line.hpp"
#include "support/check.hpp"

using srf_viz::qt::echo_text;
using srf_viz::qt::kEchoNoLimit;

TEST(echo_missing_and_undecodable) {
  CHECK(echo_text(std::nullopt).find("no message yet") != std::string::npos);
  CHECK(echo_text(std::string("{}"), false).find("cannot decode") != std::string::npos);
}

TEST(echo_indents_and_keeps_key_order) {
  CHECK(echo_text(std::string(R"({"b":1,"a":[true,null],"c":{}})")) ==
        "{\n  \"b\": 1,\n  \"a\": [\n    true,\n    null\n  ],\n  \"c\": {}\n}");
}

TEST(echo_shortens_floats_and_long_arrays_on_screen_only) {
  std::string array = "[";
  for (int i = 0; i < 40; ++i) array += (i ? "," : "") + std::to_string(i);
  array += "]";
  const std::string json = R"({"x":0.123456789,"v":)" + array + "}";
  const std::string screen = echo_text(json);
  CHECK(screen.find("0.123457") != std::string::npos);
  CHECK(screen.find("\"… 40 in total\"") != std::string::npos);
  CHECK(screen.find("\n    32") == std::string::npos);  // 33 번째부터는 안 보인다
  const std::string copy = echo_text(json, true, kEchoNoLimit);
  CHECK(copy.find("0.123456789") != std::string::npos);
  CHECK(copy.find("39") != std::string::npos);
  CHECK(copy.find("in total") == std::string::npos);
}

TEST(echo_unwraps_string_json_and_cuts_long_text) {
  const std::string text = echo_text(std::string(R"({"data":"{\"mode\":\"slam\",\"n\":2}"})"));
  CHECK(text == "{\n  \"data\": {\n    \"mode\": \"slam\",\n    \"n\": 2\n  }\n}");
  CHECK(echo_text(std::string(R"({"data":"not json"})")) == "{\n  \"data\": \"not json\"\n}");
  const std::string cut = echo_text(std::string(R"({"data":"0123456789"})"), true, 8);
  CHECK(cut.rfind("{\n  \"dat", 0) == 0);
  CHECK(cut.find("only the start of") != std::string::npos);
}

namespace {
template <class Pred>
bool wait_for(Pred pred) {
  for (int i = 0; i < 200; ++i) {
    if (pred()) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  return pred();
}
std::uint64_t count_of(const srf_viz::qt::VizModel& model, const std::string& topic) {
  for (const auto& row : model.topic_rows()) {
    if (row.topic == topic) return row.count;
  }
  return 0;
}
}  // namespace

TEST(model_muted_core_topic_drops_messages) {
  srf_engine::Context context;
  srf_viz::qt::VizModel model(context);
  srf_engine::Node node(context, "pub");
  const auto send = [&](const char* text) {
    srf_engine::msgs::String message;
    message.data = text;
    node.publish("goal_status", message, srf_engine::QOS_LATCHED);
  };
  send("a");
  CHECK(wait_for([&] { return model.goal_status() && model.goal_status()->data == "a"; }));
  model.set_topic_subscribed("goal_status", false);
  bool off = false;
  for (const auto& row : model.topic_rows()) off = off || (row.topic == "goal_status" && !row.subscribed);
  CHECK(off);
  const auto before = count_of(model, "goal_status");
  send("b");
  std::this_thread::sleep_for(std::chrono::milliseconds(60));
  CHECK(model.goal_status()->data == "a");
  CHECK(count_of(model, "goal_status") == before);
  model.set_topic_subscribed("goal_status", true);
  send("c");
  CHECK(wait_for([&] { return model.goal_status()->data == "c"; }));
  node.shutdown();
}

namespace {
// a path and the TF of a robot, as if it came from that App (receiving_origin)
void send_as(srf_engine::Node& node, std::uint64_t from, double x) {
  const srf_engine::net::detail::PublishTargetScope all{srf_engine::net::AppFilter{}};
  srf_engine::net::detail::receiving_origin() = from;
  srf_engine::msgs::Path plan;
  plan.header.frame_id = "map";
  plan.poses.resize(1);
  plan.poses[0].pose.position.x = x;
  node.publish("plan", plan, srf_engine::QOS_LATCHED);
  srf_engine::msgs::TFMessage tf;
  for (const auto& [parent, child, tx] : {std::tuple{"map", "odom", 1.0}, {"odom", "base_footprint", x}}) {
    srf_engine::msgs::TransformStamped stamped;
    stamped.header.frame_id = parent;
    stamped.child_frame_id = child;
    stamped.transform.translation.x = tx;
    stamped.transform.rotation.w = 1.0;
    tf.transforms.push_back(stamped);
  }
  node.publish("tf", tf, srf_engine::QOS_TF);
  srf_engine::net::detail::receiving_origin() = 0;
}
}  // namespace

TEST(model_keeps_last_values_per_app_and_restores_on_focus) {
  srf_engine::Context context;
  srf_viz::qt::VizModel model(context);
  srf_engine::Node node(context, "pub");
  srf_engine::net::detail::remember_app(101, "a");
  srf_engine::net::detail::remember_app(102, "b");
  const auto send = [&](std::uint64_t from, double x) { send_as(node, from, x); };
  model.set_focus_robot("a");
  model.set_targeted("b", true);  // 그리는 것은 헤더 대상 (★ a + b)
  send(101, 2.0);
  send(102, 5.0);
  CHECK(wait_for([&] { return model.drawn_apps() == std::vector<std::string>({"b", "a"}) && model.plan(); }));  // the reference last
  CHECK(model.plan()->poses[0].pose.position.x == 2.0);  // 보는 로봇 것만
  model.set_focus_robot("b");  // latched 경로를 다시 기다리지 않고 b 의 마지막 값으로
  CHECK(model.plan() && model.plan()->poses[0].pose.position.x == 5.0);
  const auto body = [&] { return model.tf_buffer().lookup_transform("map", "base_footprint").transform.translation.x; };
  CHECK(body() == 6.0);  // map→odom 1 + odom→base 5
  {
    const srf_viz::qt::AppScope scope("a");  // another App than the reference: its own values and TF
    CHECK(model.drawn_app() == "a" && model.plan()->poses[0].pose.position.x == 2.0 && body() == 3.0);
    const srf_viz::qt::AppScope none("nobody");
    CHECK(!model.plan() && !model.tf_buffer().can_transform("map", "base_footprint"));
  }
  CHECK(model.drawn_app() == "b" && body() == 6.0);

  const auto noted = [&] { return model.latest<srf_engine::msgs::String>("note_of_a_plugin"); };  // a topic that the viewer itself does not know
  CHECK(!noted());
  srf_engine::net::detail::receiving_origin() = 101;
  node.publish("note_of_a_plugin", srf_engine::msgs::String{"of a"});
  srf_engine::net::detail::receiving_origin() = 0;
  CHECK(wait_for([&] { const srf_viz::qt::AppScope scope("a"); return noted() != nullptr; }) && !noted());
  const auto rows = model.topic_rows();  // the rates are those of the reference
  CHECK(std::any_of(rows.begin(), rows.end(), [](const auto& row) { return row.topic == "plan" && row.count == 1 && row.latched && row.core; }));

  model.clear_app_data();  // the connection is gone: nothing of before is drawn, and what comes next is
  CHECK(!model.plan() && !model.tf_buffer().can_transform("map", "base_footprint"));
  send(102, 7.0);
  CHECK(wait_for([&] { return model.plan() && model.tf_buffer().can_transform("map", "base_footprint"); }) && body() == 8.0);
  node.shutdown();
}

namespace {
// an App says that it is there; heard on another thread than the screen's
void introduce(srf_engine::Node& node, std::uint64_t id, const std::string& name, int receives = 3) {
  srf_engine::net::detail::remember_app(id, name);
  const srf_engine::net::detail::PublishTargetScope all{srf_engine::net::AppFilter{}};  // not only to the ★ of this thread
  srf_engine::net::detail::receiving_origin() = id;
  node.publish("srf/apps", srf_engine::msgs::String{R"({"app":")" + name + R"(","id":"00000000000000aa","receives":)" + std::to_string(receives) + "}"});
  srf_engine::net::detail::receiving_origin() = 0;
}
// whom a command of the screen thread reaches: "" = everybody
std::string sent_to() {
  const auto entries = srf_engine::net::detail::publish_target().entries();
  return entries.empty() ? std::string() : entries.front().name;
}
}  // namespace

// ★ is taken by itself on another thread: a panel that sees the new ★ must also reach it, or it asks another robot, never asks again and stays empty
TEST(model_reference_is_the_app_that_the_screen_sends_to) {
  srf_engine::net::detail::publish_target() = {};
  srf_engine::Context context;
  srf_viz::qt::VizModel model(context);
  srf_engine::Node node(context, "pub");
  introduce(node, 101, "a");
  CHECK(wait_for([&] { return model.app_age("a") >= 0.0; }));
  CHECK(model.focus_robot() == sent_to() && model.targets().empty());  // the event loop has not run
  model.set_focus_robot("a");               // chosen by hand before that
  CHECK(model.focus_robot() == "a" && sent_to() == "a");
  node.shutdown();
  srf_engine::net::detail::publish_target() = {};
}

// ★ changes by itself on another thread: values, TF and what the screen sends change together, when the screen hears of it
TEST(model_takes_a_new_reference_for_everything_at_once) {
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  srf_engine::net::detail::publish_target() = {};
  srf_engine::Context context;
  srf_viz::qt::VizModel model(context);
  srf_engine::Node node(context, "pub");
  const auto x = [&] { return !model.plan() ? std::pair(0.0, 0.0) : std::pair(model.plan()->poses[0].pose.position.x, model.tf_buffer().lookup_transform("map", "base_footprint").transform.translation.x); };
  model.prefer_targets({"b"}, "b");
  introduce(node, 101, "a");
  CHECK(wait_for([&] { return model.ensure_targets(), model.focus_robot() == "a"; }));
  send_as(node, 101, 2.0);
  CHECK(wait_for([&] { return model.plan() && model.tf_buffer().can_transform("map", "base_footprint"); }));
  introduce(node, 102, "b");
  CHECK(wait_for([&] { return model.app_age("b") >= 0.0; }));  // the rules know it, the event loop has not run: a stop to the targets goes where the ★ is
  CHECK(model.focus_robot() == "a" && x() == std::pair(2.0, 3.0) && sent_to() == "a");
  CHECK(model.targets() == std::vector<std::string>{"a"} && model.targeted("a") && model.target_filters()[0].entries().front().name == "a");
  CHECK(wait_for([&] { QCoreApplication::processEvents(); return model.focus_robot() == "b"; }));
  CHECK(sent_to() == "b" && model.targets() == std::vector<std::string>{"b"});
  send_as(node, 102, 5.0);
  CHECK(wait_for([&] { return model.plan() && model.tf_buffer().can_transform("map", "base_footprint") && x() == std::pair(5.0, 6.0); }));
  node.shutdown();
  srf_engine::net::detail::publish_target() = {};
}

// 받는 것 (구독 · 서비스) 이 없는 App (중계만 하는 router) 은 이름순으로 앞이어도 저절로 대상이 되지 않고, 모두 선택에도 안 든다
TEST(model_does_not_target_an_app_that_receives_nothing) {
  srf_engine::Context context;
  srf_viz::qt::VizModel model(context);
  srf_engine::Node node(context, "pub");
  introduce(node, 201, "a_router", 0);
  CHECK(wait_for([&] { model.ensure_targets(); return !model.targets().empty(); }));
  CHECK(model.targets() == std::vector<std::string>{"a_router"});  // 혼자면 남긴다 (비면 명령이 모두에게 간다)
  introduce(node, 202, "t1", 3);
  introduce(node, 203, "t2", 3);
  CHECK(wait_for([&] { model.ensure_targets(); return model.targets() == std::vector<std::string>{"t1"} && model.focus_robot() == "t1"; }));
  CHECK(wait_for([&] { model.select_all_targets(); return model.targets() == std::vector<std::string>({"t1", "t2"}); }));
  node.shutdown();
}

// 고른 대상과 기준 ★ 을 이름으로 기억했다가 다시 켤 때 그 이름을 고른다
TEST(target_memory_keeps_the_choice_for_the_next_start) {
  const auto kept = [](const char* key) { return QSettings("srf", "viz").value(key).toStringList(); };
  for (const char* key : {"targets", "target_reference"}) QSettings("srf", "viz").remove(key);
  const auto start = [&](const std::function<void(srf_viz::qt::VizModel&, srf_viz::qt::TargetMemory&)>& use) {
    srf_engine::Context context;
    srf_viz::qt::VizModel model(context);
    srf_viz::qt::TargetMemory memory(model);
    srf_engine::Node node(context, "pub");
    memory.keep();  // nobody is there: what was kept stays
    model.select_all_targets();  // choosing nobody is no choice, now and for those that connect
    memory.keep();
    for (const auto& [id, name] : {std::pair{301, "m1"}, {302, "m2"}, {303, "m3"}}) {
      srf_engine::net::detail::remember_app(id, name);
      srf_engine::net::detail::receiving_origin() = id;
      node.publish("tf", srf_engine::msgs::TFMessage{}, srf_engine::QOS_TF);
      srf_engine::net::detail::receiving_origin() = 0;
    }
    CHECK(wait_for([&] { return model.robot_rows().size() == 3; }));
    model.ensure_targets();
    use(model, memory);
    node.shutdown();
  };
  start([&](auto& model, auto& memory) {
    model.set_focus_robot("m2"), model.set_targeted("m3", true), model.set_targeted("m1", false);
    memory.keep();
    CHECK(kept("targets") == QStringList({"m2", "m3"}) && kept("target_reference") == QStringList("m2"));
  });
  start([&](auto& model, auto& memory) {
    CHECK(model.targets() == std::vector<std::string>({"m2", "m3"}) && model.focus_robot() == "m2");
    model.set_targeted("m3", false);
    memory.keep();
    CHECK(kept("targets") == QStringList("m2"));
  });
  for (const QStringList& stored : {QStringList({"m2", "m9"}), QStringList({"m8", "m9"})}) {  // some or all of them are away: what a person chose is not written over
    QSettings("srf", "viz").setValue("targets", stored);
    start([&](auto& model, auto& memory) {
      CHECK(model.targets().size() == 1);
      memory.keep();
      CHECK(kept("targets") == stored);
    });
  }
  for (const char* key : {"targets", "target_reference"}) QSettings("srf", "viz").remove(key);
}

// 모든 목록의 꼴 "이름#id" (보낸 App 의 id 를 메시지에서 안다)
// the panel shows each App by itself: the reference and this viewer, as the web and the terminal do
TEST(diagnostics_panel_keeps_the_apps_apart) {
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  srf_viz::i18n::set_language("en");
  srf_engine::Context context;
  srf_viz::qt::VizWindow window(context);
  srf_viz::qt::VizPluginRegistry registry;
  srf_viz::qt::register_qt_plugins(registry, {"diagnostics"});
  window.load_plugins(registry, {"diagnostics"});
  srf_engine::Node node(context, "pub");
  const auto send = [&](std::uint64_t from, const std::string& topic, const std::string& item, int level) {
    srf_engine::msgs::DiagnosticArray array;
    if (topic != srf_engine::DIAGNOSTICS_TOPIC_NAME) array.status.push_back({level, "/Sensors"});
    array.status.push_back({level, item});
    srf_engine::net::detail::receiving_origin() = from;
    node.publish(topic, array);
    srf_engine::net::detail::receiving_origin() = 0;
  };
  introduce(node, 301, "pa23");
  introduce(node, 302, "pak");
  CHECK(wait_for([&] { return window.model().app_age("pak") >= 0.0; }));
  CHECK(wait_for([&] { QCoreApplication::processEvents(); return !window.model().targets().empty(); }));
  CHECK(window.findChild<QToolButton*>("targetButton")->accessibleName().contains("pa"));  // with the choice itself, not a second later
  window.model().select_all_targets();
  window.model().set_focus_robot("pak");
  send(301, srf_engine::DIAGNOSTICS_AGG_TOPIC_NAME, "/Sensors/lidar", 2);  // the aggregator of another robot hides nothing of the ★
  send(302, srf_engine::DIAGNOSTICS_TOPIC_NAME, "motor", 1);
  auto* tree = window.findChild<QTreeWidget*>();
  const auto shows = [&](const char* text) { return !tree->findItems(text, Qt::MatchExactly | Qt::MatchRecursive).isEmpty(); };
  CHECK(wait_for([&] { QCoreApplication::processEvents(); return shows("motor"); }));
  CHECK(!shows("lidar") && !tree->findItems("pak", Qt::MatchStartsWith).isEmpty() && tree->findItems("pa23", Qt::MatchStartsWith).isEmpty());
  CHECK(tree->parentWidget()->findChild<QLabel*>()->text().contains("pak#"));
  window.model().set_focus_robot("pa23");
  CHECK(wait_for([&] { QCoreApplication::processEvents(); return shows("lidar"); }));
  CHECK(!shows("motor") && tree->findItems("lidar", Qt::MatchExactly | Qt::MatchRecursive)[0]->parent()->isExpanded());
  node.shutdown();
}

TEST(model_app_label_knows_the_id) {
  srf_engine::Context context;
  srf_viz::qt::VizModel model(context);
  srf_engine::Node node(context, "pub");
  srf_engine::net::detail::remember_app(0x00f7d6c3aaaaaaaaULL, "pak");
  CHECK(model.app_label("pak") == "pak");  // 아직 아무것도 못 들었다
  srf_engine::net::detail::receiving_origin() = 0x00f7d6c3aaaaaaaaULL;
  node.publish("tf", srf_engine::msgs::TFMessage{}, srf_engine::QOS_TF);
  srf_engine::net::detail::receiving_origin() = 0;
  CHECK(wait_for([&] { return model.app_label("pak") == "pak#00f7d6"; }));
  CHECK(srf_viz::core::app_label("probe", "") == "probe" && srf_viz::core::app_label("viz", "0123456789abcdef") == "viz#012345");

  node.shutdown();
}

// the tab draws the cards of core::AppsModel, and a click asks the App what it publishes
TEST(apps_tab_shows_the_cards_and_the_detail) {
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  srf_viz::i18n::set_language("en");
  srf_engine::Context context;
  srf_viz::qt::VizWindow window(context);
  srf_viz::qt::VizPluginRegistry registry;
  srf_viz::qt::register_qt_plugins(registry, {"apps"});
  window.load_plugins(registry, {"apps"});
  srf_engine::Node node(context, "pub");
  const std::string pak = "00f7d6c3aaaaaaaa", pa23 = "0123456789abcdef";
  auto service = node.create_service<srf_engine::msgs::Empty, srf_engine::msgs::String>("srf/apps/" + pak, [](const srf_engine::msgs::Empty&) {
    return srf_engine::msgs::String{R"({"app":"pak","publishes":["odom"],"subscribes":["scan"],"services":[]})"};
  });
  node.publish("srf/apps", srf_engine::msgs::String{R"({"app":"pak","id":")" + pak + R"(","links":[{"app":"pa23","id":")" + pa23 + R"(","dir":"out","rtt_ms":12.0,"tx_rate":1536.0}]})"});
  auto* tree = window.findChild<QTreeWidget*>();
  const auto item = [&](const char* text) {
    const auto found = tree->findItems(text, Qt::MatchContains | Qt::MatchRecursive);
    return found.isEmpty() ? nullptr : found[0];
  };
  CHECK(wait_for([&] { QCoreApplication::processEvents(); return item("pak#00f7d6") != nullptr; }));
  CHECK(item("pa23#012345") != nullptr && item("pa23#012345")->text(6) == "12ms" && item("pa23#012345")->text(7).startsWith("↑1.5K/s"));
  auto* detail = window.findChild<QTextBrowser*>();
  emit tree->itemClicked(item("pak#00f7d6"), 0);
  CHECK(wait_for([&] { QCoreApplication::processEvents(); return detail->toPlainText().contains("odom"); }));
  node.shutdown();
}

TEST(window_view_tabs_close_and_reopen) {
  setenv("QT_QPA_PLATFORM", "offscreen", 0);
  QSettings("srf", "viz").remove("closed_views");
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  const auto menu_titles = [](QToolButton* add) {
    emit add->menu()->aboutToShow();
    QStringList out;
    for (auto* action : add->menu()->actions()) out << (action->isEnabled() ? action->text() : "-");
    return out;
  };
  {
    srf_engine::Context context;
    srf_viz::qt::VizWindow window(context);
    auto* tabs = window.findChild<QTabWidget*>("view-panel");
    auto* add = window.findChild<QToolButton*>("viewAdd");
    CHECK(tabs != nullptr && add != nullptr);
    window.add_tab(new QWidget(), "Apps");  // 플러그인 탭도 × (가운데 보기는 모두 닫을 수 있다)
    CHECK(tabs->count() == 3 && tabs->tabText(0) == "2D" && tabs->tabText(1) == "3D");
    CHECK(tabs->tabBar()->tabButton(1, QTabBar::RightSide) != nullptr && tabs->tabBar()->tabButton(2, QTabBar::RightSide) != nullptr);
    CHECK(menu_titles(add) == QStringList({"-"}));  // 모두 열려 있다
    emit tabs->tabCloseRequested(0);  // 2D 닫기 → "+ ▾" 에 · 기억
    CHECK(tabs->count() == 2 && tabs->tabText(0) == "3D");
    CHECK(QSettings("srf", "viz").value("closed_views").toStringList() == QStringList({"2D"}));
    CHECK(menu_titles(add) == QStringList({"2D"}));
    add->menu()->actions().front()->trigger();  // 다시 열면 제자리 (맨 앞) 에, 보인다
    CHECK(tabs->count() == 3 && tabs->tabText(0) == "2D" && tabs->currentIndex() == 0);
    CHECK(tabs->tabBar()->tabButton(0, QTabBar::RightSide) != nullptr);
    CHECK(QSettings("srf", "viz").value("closed_views").toStringList().isEmpty());
    emit tabs->tabCloseRequested(1);  // 3D 닫은 채 끝낸다
  }
  {
    srf_engine::Context context;  // 다음 실행 (노드 이름이 겹치지 않게 새 Context)
    srf_viz::qt::VizWindow window(context);  // 다음 실행: 3D 는 닫힌 채 시작
    auto* tabs = window.findChild<QTabWidget*>("view-panel");
    CHECK(tabs->count() == 1 && tabs->tabText(0) == "2D");
    CHECK(menu_titles(window.findChild<QToolButton*>("viewAdd")) == QStringList({"3D"}));
  }
  QSettings("srf", "viz").remove("closed_views");
  {
    srf_engine::Context context;
    srf_viz::qt::VizWindow window(context, nullptr, {}, false);  // a viewer of several Apps: "Apps" first, as in the web
    auto* tabs = window.findChild<QTabWidget*>("view-panel");
    CHECK(tabs->count() == 0);
    window.add_tab(new QWidget(), "Apps");
    window.add_scene_views(), window.add_scene_views();
    CHECK(tabs->count() == 3 && tabs->tabText(1) == "2D map" && tabs->tabText(2) == "3D map");
    window.set_tab("3d");
    CHECK(tabs->currentIndex() == 2);
  }
}

// 닫은 것은 그 플러그인을 안 켠 날에도 잊지 않는다. 기본 탭은 닫아 둔 것을 열지 않고, --tab 으로 고른 것은 연다
TEST(window_keeps_closed_views_and_opens_the_one_asked_for) {
  setenv("QT_QPA_PLATFORM", "offscreen", 0);
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  const auto closed = [] { return QSettings("srf", "viz").value("closed_views").toStringList(); };
  QSettings("srf", "viz").setValue("closed_views", QStringList({"Not loaded", "3D"}));
  srf_engine::Context context;
  srf_viz::qt::VizWindow window(context);
  auto* tabs = window.findChild<QTabWidget*>("view-panel");
  window.add_tab(new QWidget(), "Log");
  window.set_tab("3d");
  CHECK(tabs->count() == 2 && tabs->currentIndex() == 0);
  emit tabs->tabCloseRequested(1);
  CHECK(closed() == QStringList({"Not loaded", "3D", "Log"}));
  window.set_tab("3d", true);
  CHECK(tabs->tabText(tabs->currentIndex()) == "3D" && closed() == QStringList({"Not loaded", "Log"}));
  window.set_tab("log", true);
  CHECK(tabs->tabText(tabs->currentIndex()) == "Log" && closed() == QStringList("Not loaded"));
  window.set_tab("nobody", true);
  CHECK(tabs->currentIndex() == 0);
  QSettings("srf", "viz").remove("closed_views");

  const auto options = [](std::vector<const char*> args) {
    srf_viz::qt::VizOptions out;
    bool help = false;
    std::string error;
    CHECK(srf_viz::qt::parse_viz_options(static_cast<int>(args.size()), const_cast<char**>(args.data()), {}, out, help, error));
    return out;
  };
  CHECK(!options({"viz"}).open_tab && options({"viz", "--tab", "2d"}).open_tab && options({"viz", "--tab", "2d"}).tab == "2d");
  srf_viz::i18n::set_language("en");
}

TEST(window_offline_note_fits_a_narrow_view) {
  setenv("QT_QPA_PLATFORM", "offscreen", 0);
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  srf_engine::Context context;
  srf_viz::qt::VizWindow window(context);
  window.show();
  window.set_connection_status(false, "");
  auto* note = window.findChild<QLabel*>("offlineOverlay");
  auto* tabs = window.findChild<QTabWidget*>("view-panel");
  const auto inside = [&] {
    QApplication::processEvents();
    return note->isVisible() && note->x() >= 0 && note->geometry().right() < tabs->width() && std::abs(note->geometry().center().x() - tabs->rect().center().x()) <= 1;
  };
  const int wide = note->width(), low = note->height();
  CHECK(inside());
  window.resize(560, 500);
  CHECK(inside() && note->width() < wide && note->height() > low);  // it breaks its lines
  window.resize(1300, 700);
  CHECK(inside() && note->width() == wide && note->height() == low);
}

// 패널의 첫 줄: 명령이 누구에게 가는가. 패널의 단추는 짧은 이름으로
TEST(window_panels_say_who_gets_their_commands) {
  setenv("QT_QPA_PLATFORM", "offscreen", 0);
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  for (const char* key : {"targets", "target_reference", "hide_right"}) QSettings("srf", "viz").remove(key);
  srf_engine::Context context;
  srf_viz::qt::VizWindow window(context);
  srf_engine::Node node(context, "pub");
  for (const char* route : {"reference", "targets", "none"}) {
    auto* dock = new QDockWidget(route, &window);
    dock->setProperty("srfRoute", route);
    dock->setProperty("srfTab", QString("short ") + route);
    dock->setWidget(new QWidget());
    window.add_dock(dock, Qt::RightDockWidgetArea);
  }
  window.show();
  for (const auto& [id, app_name] : {std::pair{401, "r1"}, {402, "r2"}}) {
    srf_engine::net::detail::remember_app(id, app_name);
    srf_engine::net::detail::receiving_origin() = id;
    node.publish("tf", srf_engine::msgs::TFMessage{}, srf_engine::QOS_TF);
    srf_engine::net::detail::receiving_origin() = 0;
  }
  const auto lines = window.findChildren<QLabel*>("panelRoute");
  const auto buttons = window.findChildren<QToolButton*>("panelTab");
  CHECK(lines.size() == 3 && buttons.size() == 3 && buttons[1]->text() == "short targets");
  if (lines.size() != 3 || buttons.size() != 3) return;
  CHECK(wait_for([&] {
    QApplication::processEvents();
    window.model().set_focus_robot("r1"), window.model().set_targeted("r2", true);
    return lines[1]->text().contains("r2") && lines[0]->text().contains("+1");
  }));
  CHECK(lines[1]->text().startsWith("→ ★ r1") && !lines[0]->text().contains("r2"));
  buttons[1]->click();
  CHECK(lines[1]->isVisible() && !lines[0]->isVisible());
  buttons[2]->click();
  CHECK(!lines[2]->isVisible());  // it asks nobody
  node.shutdown();
}

TEST(picture_of_an_image_message) {
  srf_engine::msgs::Image depth;
  depth.width = 3, depth.height = 1, depth.encoding = "16UC1";
  depth.data = {200, 0, 0, 0, 0xb8, 0x0b};  // 0.2 m · not measured · 3.0 m
  const QImage colors = srf_viz::qt::picture_of(depth);
  CHECK(colors.pixelColor(0, 0).blue() > 100 && colors.pixelColor(0, 0).red() == 0 && colors.pixelColor(1, 0) == QColor(Qt::black) && colors.pixelColor(2, 0).red() > 100 && colors.pixelColor(2, 0).blue() == 0);
  srf_engine::msgs::Image bgr;
  bgr.width = 1, bgr.height = 1, bgr.encoding = "bgr8", bgr.data = {1, 2, 3};
  CHECK(srf_viz::qt::picture_of(bgr).pixelColor(0, 0) == QColor(3, 2, 1));
  bgr.height = 2;  // too few bytes
  depth.data.pop_back();
  CHECK(srf_viz::qt::picture_of(bgr).isNull() && srf_viz::qt::picture_of(depth).isNull());
}

TEST(window_of_the_targets_stops_a_robot_and_resets_it) {
  setenv("QT_QPA_PLATFORM", "offscreen", 0);
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  srf_engine::Context::Options at;
  at.name = at.network.name = "pak";
  at.network.host = "127.0.0.1", at.network.announce = false, at.network.security = false;
  srf_engine::Context robot_context(at);
  srf_engine::Node robot(robot_context, "robot");
  std::atomic<bool> on{false}, paused{false};
  robot.create_service<srf_engine::msgs::String, srf_engine::msgs::TriggerResponse>("hardware/e_stop_trigger", [&](const srf_engine::msgs::String& level) {
    (level.data == "1" ? paused : on) = true;
    return srf_engine::msgs::TriggerResponse{true, ""};
  });
  std::atomic<bool> named{false}, refuse{true};
  std::atomic<const char*> why{"still ending: drive"};
  robot.create_service<srf_engine::msgs::String, srf_engine::msgs::TriggerResponse>("hardware/e_stop_reset", [&](const srf_engine::msgs::String& press) {
    if (refuse) return srf_engine::msgs::TriggerResponse{false, why.load()};
    on = paused = false, named = press.data == "press-1";
    return srf_engine::msgs::TriggerResponse{true, ""};
  });
  robot.subscribe<srf_engine::msgs::Twist>("cmd_vel", [](const srf_engine::msgs::Twist&) {});  // takes commands: the window makes it the target
  robot.create_timer(0.1, [&] { robot.publish("hardware/e_stop_press", srf_engine::msgs::String{"press-1"}, srf_engine::QOS_LATCHED), robot.publish("hardware/e_stop_level", srf_engine::msgs::String{on ? "0" : paused ? "1" : ""}, srf_engine::QOS_LATCHED); });
  srf_engine::Context::Options viewer;
  viewer.name = viewer.network.name = "viz";
  viewer.network.announce = false, viewer.network.security = false;
  viewer.network.add_server("127.0.0.1", robot_context.peer_network()->port());
  srf_engine::Context context(viewer);
  srf_viz::qt::VizWindow window(context);
  window.show();
  const auto until = [&](auto done) {  // the window asks the model every 0.3 s
    for (int i = 0; i < 5 && !wait_for([&] { app.processEvents(); return done(); }); ++i) {}
    return done();
  };
  auto* open = window.findChild<QToolButton*>("targetButton");
  CHECK(open != nullptr);
  CHECK(until([&] { return !window.model().robot_rows().empty(); }) && open->isVisible() && open->toolTip().contains("E-STOP"));
  open->click();
  auto* menu = window.findChild<QWidget*>("targetMenu");
  CHECK(menu != nullptr);
  auto* all = menu->findChild<QPushButton*>("eStopAll");
  auto* one = menu->findChild<QPushButton*>("eStopRow");
  auto* pause = menu->findChild<QPushButton*>("ePauseRow");
  CHECK(all != nullptr && one != nullptr && pause != nullptr && menu->findChild<QPushButton*>("ePauseAll") != nullptr);
  CHECK(until([&] { return one->isEnabled(); }) && all->isVisible() && pause->isEnabled() && one->property("stop") == "e_stop" && pause->property("stop") == "e_pause");
  const auto lit = [&] { return one->property("on").toBool(); };
  const auto after = [&](int ms) {
    const auto start = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() - start < std::chrono::milliseconds(ms)) app.processEvents(), std::this_thread::sleep_for(std::chrono::milliseconds(5));
    return on.load();
  };
  const auto finger = [&](bool down) {  // on the button
    QMouseEvent event(down ? QEvent::MouseButtonPress : QEvent::MouseButtonRelease, one->rect().center(), one->mapToGlobal(one->rect().center()), Qt::LeftButton, down ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(one, &event);
  };
  const auto hold = [&](int ms) { finger(true), after(ms), finger(false); };
  const auto hold_until_reset = [&] {  // the button counts its ticks, not the time: on a busy PC they take longer than a second
    finger(true);
    const bool reset = until([&] { return !on.load(); });
    finger(false);
    return reset;
  };
  refuse = false;
  hold(20), hold(20);  // twice, as a person in a hurry
  CHECK(until([&] { return on.load() && lit(); }));
  hold(600);  // too short: one more press
  CHECK(after(800));
  if (const char* path = std::getenv("SRF_E_STOP_SHOT")) menu->grab().save(path);
  CHECK(hold_until_reset() && until([&] { return !lit(); }));
  CHECK(!after(800));  // its release was no press
  const auto key = [&](Qt::Key which, const char* text) {
    QKeyEvent press(QEvent::KeyPress, which, Qt::NoModifier, text);
    QApplication::sendEvent(menu, &press);
  };
  key(Qt::Key_E, "e");
  CHECK(until([&] { return on.load() && lit(); }));
  key(Qt::Key_R, "r");
  CHECK(until([&] { return !on.load() && one->isEnabled(); }));
  pause->click();
  CHECK(until([&] { return paused.load() && !on && pause->property("on").toBool() && !lit(); }));
  key(Qt::Key_R, "r");
  CHECK(until([&] { return !paused.load() && !pause->property("on").toBool(); }));
  refuse = true, named = false;
  all->click();
  auto* state = menu->findChild<QLabel*>("eStopState");
  CHECK(state != nullptr);
  const auto says = [&](const char* text) { return state->text().contains(QString::fromUtf8(text)); };
  CHECK(until([&] { return on.load() && lit() && state->text() == "no torque · hold 1 s to reset"; }));
  key(Qt::Key_R, "r");
  CHECK(until([&] { return says("still ending: drive"); }));  // refused: says why, in the language of the reader
  srf_viz::i18n::set_language("ko");
  CHECK(until([&] { return says("아직 끝나는 중: drive"); }));
  why = "still commanded: arm_joint_command";
  key(Qt::Key_R, "r");
  CHECK(until([&] { return says("아직 명령이 들어온다: arm_joint_command. 손을 떼고 2초 뒤 다시 푸세요"); }));
  srf_viz::i18n::set_language("en");
  CHECK(on.load());
  refuse = false;
  key(Qt::Key_R, "r");
  CHECK(until([&] { return !on.load() && state->text().isEmpty(); }));
  CHECK(named.load());

  // a robot that only pak is connected to: "E-STOP all" does not stop it, so a line says so
  srf_engine::Context::Options beyond;
  beyond.name = beyond.network.name = "pa23";
  beyond.network.announce = false, beyond.network.security = false;
  beyond.network.add_server("127.0.0.1", robot_context.peer_network()->port());
  srf_engine::Context pa23(beyond);
  srf_engine::Node other(pa23, "robot");
  other.create_service<srf_engine::msgs::TriggerRequest, srf_engine::msgs::TriggerResponse>("hardware/e_stop_trigger", [](const srf_engine::msgs::TriggerRequest&) { return srf_engine::msgs::TriggerResponse{true, ""}; });
  const auto name_at = [](const QPushButton* stop) { return stop->parentWidget()->findChildren<QLabel*>()[1]->text(); };
  const auto stop_of = [&](const char* robot) -> QPushButton* {  // by name: pa23 is first or last, as its card came through pak or not
    for (auto* stop : menu->findChildren<QPushButton*>("eStopRow"))
      if (stop->isVisible() && name_at(stop).startsWith(robot)) return stop;
    return nullptr;
  };
  CHECK(until([&] {
    const auto* stop = stop_of("pa23");
    return stop != nullptr && !stop->isEnabled() && stop->parentWidget()->findChild<QLabel*>("eStopState")->text() == "unknown: this viewer is not connected to it";
  }));

  // a finger is on the stop of pak: its row stays, though another App comes before it now
  auto& model = window.model();
  one = stop_of("pak");
  one->setDown(true);
  srf_engine::Context::Options third = beyond;
  third.name = third.network.name = "oak";
  srf_engine::Context oak(third);
  CHECK(until([&] { const auto rows = model.robot_rows(); return !rows.empty() && rows.front().name == "oak"; }));
  after(1200);
  CHECK(name_at(one).startsWith("pak#"));
  one->setDown(false);
  CHECK(until([&] { return stop_of("oak") != nullptr && !name_at(one).startsWith("pak#"); }));
  CHECK(stop_of("pak")->parentWidget()->property("cur").toBool());  // the keys moved with it

  // the body of a row chooses that robot alone. Not the reset of its E-STOP, nor a press that slid off a button, nor the end of the row
  model.set_targeted("pak", true), model.set_targeted("pa23", true), model.set_focus_robot("pa23");
  const auto both = [&] { return model.targets().size() == 2 && model.focus_robot() == "pa23"; };
  CHECK(both());
  CHECK(until([&] { return name_at(stop_of("pa23")).startsWith("pa23#"); }));  // it is heard, and the rows stay from here on
  one = stop_of("pak");
  pause = one->parentWidget()->findChild<QPushButton*>("ePauseRow"), state = one->parentWidget()->findChild<QLabel*>("eStopState");
  one->click();
  CHECK(until([&] { return on.load() && lit(); }));
  CHECK(hold_until_reset() && until([&] { return !on.load() && !lit(); }) && both());
  QWidget* row = one->parentWidget();
  const auto drag = [&](QWidget* from, QPoint a, QPoint b) {  // both in the row
    for (const bool down : {true, false}) {
      const QPoint at = from->mapFrom(row, down ? a : b);
      QMouseEvent event(down ? QEvent::MouseButtonPress : QEvent::MouseButtonRelease, at, from->mapToGlobal(at), Qt::LeftButton, down ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
      QApplication::sendEvent(from, &event);
    }
  };
  const QPoint label = row->findChildren<QLabel*>()[1]->geometry().center();
  drag(pause, pause->geometry().center(), label);
  CHECK(both() && !paused);
  drag(row, state->geometry().center(), state->geometry().center());
  drag(row, {(pause->geometry().right() + one->geometry().left()) / 2, label.y()}, {(pause->geometry().right() + one->geometry().left()) / 2, label.y()});
  CHECK(both());
  drag(row, label, label);
  CHECK(model.targets() == std::vector<std::string>({"pak"}) && model.focus_robot() == "pak");
}

// A viewer without a network: the picker opens, without the servers
TEST(target_picker_opens_without_a_network) {
  setenv("QT_QPA_PLATFORM", "offscreen", 0);
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  srf_engine::Context context;
  srf_viz::qt::VizWindow window(context);
  window.show();
  CHECK(context.peer_network() == nullptr);
  window.findChild<QToolButton*>("targetButton")->click();
  auto* menu = window.findChild<QWidget*>("targetMenu");
  CHECK(menu != nullptr && menu->isVisible() && menu->findChild<QWidget*>("appServers") == nullptr);
}

TEST(target_picker_adds_disconnects_and_removes_a_server) {
  setenv("QT_QPA_PLATFORM", "offscreen", 0);
  int argc = 1;
  char name[] = "test";
  char* argv[] = {name, nullptr};
  QApplication app(argc, argv);
  srf_viz::i18n::set_language("en");
  srf_engine::Context::Options pak;
  pak.name = pak.network.name = "pak";
  pak.network.announce = false, pak.network.security = false;
  pak.network.host = "127.0.0.1";
  srf_engine::Context robot(pak);
  srf_engine::Context::Options viewer;
  viewer.name = viewer.network.name = "viz";
  viewer.network.announce = false, viewer.network.security = false, viewer.network.standby = true;
  srf_engine::Context context(viewer);
  srf_viz::qt::VizWindow window(context);
  window.show();
  const auto until = [&](auto done) {
    for (int i = 0; i < 5 && !wait_for([&] { app.processEvents(); return done(); }); ++i) {}
    return done();
  };
  window.findChild<QToolButton*>("targetButton")->click();  // there without any App too: this is where one is added
  auto* menu = window.findChild<QWidget*>("targetMenu");
  CHECK(menu != nullptr && menu->findChild<QPushButton*>("serverToggle") == nullptr);
  auto* form = menu->findChild<QWidget*>("serverForm");
  CHECK(form != nullptr && form->isHidden());
  const auto connected = [&] { return context.peer_network()->peers().size() == 1; };
  const auto type = [&](const char* address) {
    menu->findChild<QPushButton*>("serverAdd")->click();
    form->findChild<QLineEdit*>("serverAddress")->setText(address);
    QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    QApplication::sendEvent(form->findChild<QLineEdit*>("serverAddress"), &enter);
  };
  type("127.0.0.1:1");  // nobody there: says so, and the form stays
  auto* said = form->findChild<QLabel*>("serverFormSaid");
  CHECK(until([&] { return said->text().startsWith("127.0.0.1:1: "); }) && !form->isHidden() && context.peer_network()->peers().empty());
  form->findChild<QLineEdit*>("serverName")->setText("arm");
  form->findChild<QLineEdit*>("serverAddress")->setText(QString(" 127.0.0.1:%1 ").arg(robot.peer_network()->port()));
  form->findChild<QPushButton*>("serverGo")->click();
  CHECK(until([&] { return form->isHidden() && connected(); }));
  CHECK(QApplication::focusWidget() == menu);  // not the next button
  const auto button = [&](const char* which) { return menu->findChild<QPushButton*>(which); };
  CHECK(until([&] { return button("serverToggle") != nullptr && button("serverToggle")->text() == QObject::tr("srf-viz.app_servers.disconnect") && button("serverToggle")->isEnabled(); }));
  if (const char* path = std::getenv("SRF_SERVERS_SHOT")) menu->grab().save(path);
  button("serverToggle")->click();
  CHECK(until([&] { return !connected() && button("serverToggle")->isEnabled() && button("serverToggle")->text() == QObject::tr("srf-viz.app_servers.connect"); }));
  button("serverRemove")->click();
  CHECK(button("serverRemove")->text() == QObject::tr("srf-viz.app_servers.really_remove") && button("serverRemove")->isVisible());  // asks once
  button("serverRemove")->click();
  CHECK(until([&] { return !button("serverRemove")->isVisible(); }));
}

TEST(point_style_is_remembered_and_the_layer_draws_points_and_boxes) {
  setenv("QT_QPA_PLATFORM", "offscreen", 0);
  QSettings("srf", "viz").remove("test_cloud");
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  {
    srf_viz::qt::PointStyle style("test_cloud");
    CHECK(style.name() == "Points" && !style.cells());  // at first the first one
    style.findChild<QComboBox*>()->setCurrentText("Boxes");
  }
  {
    srf_viz::qt::PointStyle style("test_cloud");
    CHECK(style.name() == "Boxes" && style.cells());
    srf_viz::qt::PointCloudLayer layer(style);
    srf_viz::core::ColorPoints points;  // a floor of 1 m, a point every 5 cm
    for (int i = 0; i < 400; ++i) {
      points.xyz.insert(points.xyz.end(), {static_cast<float>(i % 20) * 0.05F + 0.02F, static_cast<float>(i / 20) * 0.05F + 0.02F, 0.02F});
      points.rgb.push_back(0xff0000);
    }
    layer.set_points(points);
    // from 2 m above the middle of the floor, 1 m = 200 px
    QMatrix4x4 to_clip;
    to_clip.perspective(2.0F * static_cast<float>(qRadiansToDegrees(std::atan(0.5))), 1.0F, 0.1F, 100.0F);
    to_clip.lookAt({0.5F, 0.5F, 2.0F}, {0.5F, 0.5F, 0.0F}, {0.0F, 1.0F, 0.0F});
    srf_viz::qt::SceneCanvas canvas;
    int drawn = 0;
    const auto picture = [&] {
      QImage image(400, 400, QImage::Format_ARGB32_Premultiplied);
      image.fill(Qt::black);
      QPainter painter(&image);
      canvas.paint(painter, {to_clip}, [&](const auto& screens, auto& pixels, bool moving) { return ++drawn, layer.draw(screens.at(0), pixels, 1.0, moving); });
      return image;
    };
    const auto red = [](const QImage& image) {
      int count = 0;
      for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x) count += qRed(image.pixel(x, y)) > 150 && qGreen(image.pixel(x, y)) < 20 ? 1 : 0;
      return count;
    };
    const auto wait = [](const auto& there) {
      for (int i = 0; i < 500 && !there(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        QCoreApplication::processEvents();
      }
      return there();
    };
    QObject::connect(&layer, &srf_viz::qt::PointCloudLayer::changed, [&canvas] { canvas.refresh(); });
    CHECK(red(picture()) < 400 * 13 * 13);  // the boxes are being made: points of 12 px, with gaps
    CHECK(wait([&] { return layer.box_size() > 0.0; }));
    CHECK(red(picture()) > 38000);  // 1 m of floor without a gap
    const int before = drawn;
    picture();
    CHECK(drawn == before);  // neither the eye nor the points changed
    style.show_drawn_size(layer.box_size());
    CHECK(style.findChild<QDoubleSpinBox*>()->text().contains("0.05"));
    // Voxels: a size of its own (5 cm at first). One point in each cell: with at least 2 nothing is left
    const auto combos = style.findChildren<QComboBox*>();
    combos.at(0)->setCurrentText("Voxels");
    CHECK(combos.at(1)->currentText() == "5 cm");
    combos.at(1)->setCurrentText("10 cm");
    style.findChild<QSpinBox*>()->setValue(2);
    combos.at(1)->setCurrentText("2 cm");
    CHECK(wait([&] { return red(picture()) == 0; }));
    const QSettings saved("srf", "viz");
    CHECK(saved.value("test_cloud/voxel_size").toDouble() == 0.02 && saved.value("test_cloud/min_points").toInt() == 2 && !saved.contains("test_cloud/size"));
    srf_viz::qt::PointStyle other("test_cloud", {"Mesh", "Points"});
    CHECK(other.name() == "Mesh");  // the kept word is not in this list: the first
    other.disable("Mesh", "no faces");
    other.tell("40 %");
    const auto labels = other.findChildren<QLabel*>();
    CHECK(std::any_of(labels.begin(), labels.end(), [](const QLabel* label) { return label->text() == "no faces"; }));
  }
  QSettings("srf", "viz").remove("test_cloud");
}

TEST(app_model_draws_each_visual_and_moves_the_links_on_the_arm) {
  const auto folder = std::filesystem::temp_directory_path() / "srf_viz_robot_model";
  std::filesystem::create_directories(folder / "meshes");
  {  // 삼각형 하나짜리 이진 STL (mm)
    std::string data(84 + 50, '\0');
    const std::uint32_t count = 1;
    const float corners[9] = {0, 0, 0, 10, 0, 0, 0, 10, 0};
    std::memcpy(data.data() + 80, &count, 4);
    std::memcpy(data.data() + 84 + 12, corners, sizeof corners);
    std::ofstream(folder / "meshes" / "part.stl", std::ios::binary) << data;
  }
  srf_engine::Context::Options options;
  options.packages = {{"bot", folder.string()}};
  srf_engine::Context context(options);
  srf_viz::qt::VizModel model(context);
  srf_engine::Node node(context, "pub");
  srf_engine::msgs::String urdf;
  urdf.data = R"(<robot name="r"><link name="base_link">
    <visual><geometry><mesh filename="package://bot/meshes/part.stl" scale="0.001 0.001 0.001"/></geometry></visual>
    <visual><geometry><box size="0.1 0.1 0.1"/></geometry></visual></link>
    <link name="arm"><visual><geometry><mesh filename="package://bot/meshes/none.stl"/></geometry></visual>
      <collision><geometry><cylinder radius="0.02" length="0.1"/></geometry></collision></link>
    <link name="end_effector_link"/><link name="finger"><visual><geometry><mesh filename="package://bot/meshes/finger.dae"/></geometry></visual>
      <collision><geometry><mesh filename="package://bot/meshes/part.stl" scale="0.001 0.001 0.001"/></geometry></collision></link>
    <joint name="j" type="revolute"><parent link="base_link"/><child link="arm"/><limit lower="-1" upper="1" effort="1" velocity="1"/></joint>
    <joint name="e" type="fixed"><parent link="arm"/><child link="end_effector_link"/></joint>
    <joint name="f" type="fixed"><parent link="arm"/><child link="finger"/></joint></robot>)";
  node.publish("robot_description", urdf, srf_engine::QOS_LATCHED);
  CHECK(wait_for([&] { return model.robot_description() != nullptr; }));
  const auto here = [](const std::string&) { return std::optional(srf_engine::msgs::Transform{}); };
  const auto parts = model.robot_model().visuals(here);
  CHECK(parts.size() == 4);  // 메시 · 상자 (visual 마다) · 못 읽은 메시 대신 충돌 원통 · 충돌 메시
  if (parts.size() == 4) {
    CHECK(parts[3].triangles->size() == 1);
    CHECK(parts[0].triangles->size() == 1 && std::abs((*parts[0].triangles)[0][1].x() - 0.01F) < 1e-6F);
    CHECK(parts[0].solid->triangles() == 1 && parts[1].solid->triangles() == 12);
    CHECK(parts[1].triangles->size() == 12);
    CHECK(parts[2].triangles->size() > 12);
  }
  // 사슬 (arm · end_effector_link) 을 옮기면 TF 를 모르는 finger 는 빠지고 사슬은 옮긴 자세 그대로
  const auto posed = model.robot_model().posed_links({{{0, 0, 1}, {}}, {{0, 0, 2}, {}}});
  CHECK(posed.size() == 2 && posed.at("end_effector_link").translation.z == 2.0);
  CHECK(model.robot_model().posed_links({{{0, 0, 1}, {}}}).empty());  // 길이가 다른 사슬
  // 관절값으로 본 자세: 그 관절 아래 것만 옮긴다
  srf_engine::msgs::TFMessage tf;
  for (const auto& [parent, child, x] : {std::tuple{"map", "base_link", 0.5}, {"base_link", "arm", 0.0}, {"arm", "end_effector_link", 0.2}}) {
    srf_engine::msgs::TransformStamped stamped;
    stamped.header.frame_id = parent, stamped.child_frame_id = child, stamped.transform.translation.x = x, stamped.transform.rotation.w = 1.0;
    tf.transforms.push_back(stamped);
  }
  node.publish("tf", tf, srf_engine::QOS_TF);
  CHECK(wait_for([&] { return model.transform_in_fixed("end_effector_link").has_value(); }));
  CHECK(model.robot_model().moved_links({{"j", 0.0}}).empty());
  const auto moved = model.robot_model().moved_links({{"j", 0.5}});
  CHECK(moved.size() == 2 && !moved.contains("base_link") && !moved.contains("finger"));
  if (moved.contains("arm")) CHECK(std::abs(moved.at("arm").translation.x - 0.5) < 1e-9 && std::abs(moved.at("arm").rotation.x - std::sin(0.25)) < 1e-9);
  node.shutdown();
  std::filesystem::remove_all(folder);
}

// COLLADA: 노드의 자리 · 단위 · 배율, 재질마다 한 조각, 사각형은 둘로 (웹 test_urdf_mesh.mjs 와 같은 파일). 못 읽는 것은 까닭과 함께 던진다
TEST(robot_mesh_reads_collada) {
  const auto file = std::filesystem::temp_directory_path() / "srf_viz_robot_mesh.dae";
  const auto read = [&file](const std::string& nodes, const std::string& faces) {
    std::ofstream(file) << R"(<?xml version="1.0"?><COLLADA version="1.4.1"><asset><unit name="cm" meter="0.01"/><up_axis>Y_UP</up_axis></asset>
      <library_effects><effect id="e"><profile_COMMON><technique sid="c"><lambert><diffuse><color>1 0.5 0 1</color></diffuse></lambert></technique></profile_COMMON></effect></library_effects>
      <library_materials><material id="red"><instance_effect url="#e"/></material></library_materials>
      <library_geometries><geometry id="g"><mesh><source id="s"><float_array count="12">0 0 0 100 0 0 100 100 0 0 100 0</float_array><technique_common><accessor source="#s" count="4" stride="3"/></technique_common></source>
      <vertices id="v"><input semantic="POSITION" source="#s"/></vertices>)" << faces << R"(</mesh></geometry></library_geometries>
      <library_visual_scenes><visual_scene id="w">)" << nodes << R"(</visual_scene></library_visual_scenes><scene><instance_visual_scene url="#w"/></scene></COLLADA>)";
    return srf_viz::qt::RobotMesh::read(file.string(), {1, -1, 1});
  };
  const auto refuses = [&read](const std::string& nodes, const std::string& faces) {
    try {
      (void)read(nodes, faces);
    } catch (const std::runtime_error&) {
      return true;
    }
    return false;
  };
  const std::string plate = R"(<instance_geometry url="#g"><bind_material><technique_common><instance_material symbol="m" target="#red"/></technique_common></bind_material></instance_geometry>)";
  const auto pieces = read(R"(<!-- <node> --><node><translate>0 0 10</translate><node><rotate>0 0 1 90</rotate>)" + plate + "</node></node>",
    R"(<triangles material="m" count="1"><input semantic="NORMAL" source="#n" offset="1"/><input semantic="VERTEX" source="#v" offset="0"/><p>0 9 1 9 2 9</p></triangles>
       <polylist count="1"><input semantic="VERTEX" source="#v" offset="0"/><vcount>4</vcount><p>0 1 2 3</p></polylist>)");
  CHECK(pieces.size() == 2);
  for (const auto& piece : pieces) {
    CHECK(piece.triangles->size() == (piece.color ? 1U : 2U) && piece.solid->triangles() == piece.triangles->size());
    if (!piece.color) continue;
    CHECK(piece.color->red() == 255 && piece.color->green() == 128 && piece.color->blue() == 0);
    CHECK(((*piece.triangles)[0][2] - QVector3D(-1.0F, -1.0F, 0.1F)).length() < 1e-5F);
  }
  CHECK(refuses("", ""));  // 삼각형이 없다
  CHECK(refuses("<node>" + plate + "</node>", R"(<triangles><input semantic="VERTEX" source="#v" offset="0"/><p>0 1 7</p></triangles>)"));  // 없는 꼭짓점
  CHECK(refuses("<node>", ""));  // 안 닫혔다
  CHECK(refuses(R"(<node id="loop"><instance_node url="#loop"/></node>)", ""));  // 돌고 돈다
  std::filesystem::remove(file);
}

// 창을 닫는 동안에도 메시지는 온다: 지워지는 플러그인에 콜백이 돌지 않고, 플러그인이 닫히며 내는 것 (텔레옵의 정지) 은 나간다
TEST(closing_the_window_ends_callbacks_before_plugins) {
  setenv("QT_QPA_PLATFORM", "offscreen", 0);
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  struct Seen {
    std::atomic<bool> closed{false};
    std::atomic<int> before{0}, after{0};
  };
  struct Listener : srf_viz::qt::VizPlugin {
    explicit Listener(std::shared_ptr<Seen> value) : VizPlugin({"listener", "Listener", "1.0", {}}), seen(std::move(value)) {}
    void initialize(srf_viz::qt::VizHost& value) override {
      host = &value;
      host->model().node().subscribe<srf_engine::msgs::String>("busy", [seen = seen](const srf_engine::msgs::String&) { ++(seen->closed ? seen->after : seen->before); });
    }
    void shutdown() override {
      seen->closed = true;
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
      host->model().publish_cmd_vel(0.0, 0.0);
    }
    std::shared_ptr<Seen> seen;
    srf_viz::qt::VizHost* host = nullptr;
  };
  const auto seen = std::make_shared<Seen>();
  srf_engine::Context context;
  srf_engine::Node other(context, "robot");
  std::atomic<int> stops{0};
  other.subscribe<srf_engine::msgs::Twist>("cmd_vel_teleop", [&](const srf_engine::msgs::Twist&) { ++stops; });
  std::atomic<bool> done{false};
  std::thread busy([&] { while (!done) other.publish("busy", srf_engine::msgs::String{"x"}), std::this_thread::sleep_for(std::chrono::microseconds(200)); });
  {
    srf_viz::qt::VizWindow window(context);
    srf_viz::qt::VizPluginRegistry registry;
    registry.add("listener", [&] { return std::make_unique<Listener>(seen); });
    window.load_plugins(registry, {"listener"});
    CHECK(wait_for([&] { return seen->before > 0; }));
  }
  done = true;
  busy.join();
  CHECK(seen->closed && seen->after == 0);
  CHECK(wait_for([&] { return stops == 1; }));
}

TEST(topic_dialog_shows_the_newest_of_two_nodes) {  // 남아 있던 값 (latched) 둘이 한꺼번에 온다: 옛것이 남지 않는다
  setenv("QT_QPA_PLATFORM", "offscreen", 0);
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  srf_engine::Context context;
  srf_viz::qt::VizModel model(context);
  srf_engine::Node first(context, "one"), second(context, "two");
  first.publish("goal_status", srf_engine::msgs::String{"older"}, srf_engine::QOS_LATCHED);
  second.publish("goal_status", srf_engine::msgs::String{"newer"}, srf_engine::QOS_LATCHED);
  CHECK(wait_for([&] { return model.goal_status() && model.goal_status()->data == "newer"; }));
  auto* dialog = new srf_viz::qt::TopicDialog(model, "goal_status");
  auto* echo = dialog->findChild<QPlainTextEdit*>("topicEcho");
  for (int i = 0; i < 200 && !echo->toPlainText().contains("newer"); ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    QCoreApplication::processEvents();
  }
  CHECK(echo->toPlainText().contains("newer"));
  delete dialog;
}

// run_in_background: 부른 스레드의 대상 ★ 에게 부른다. 답 없는 App 을 기다리는 중에 창을 닫으면 바로 깨고, 플러그인 · 노드는 work 가 끝난 뒤에 지운다
TEST(background_work_asks_the_reference_and_ends_before_the_window) {
  using srf_engine::msgs::String;
  setenv("QT_QPA_PLATFORM", "offscreen", 0);
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  const auto options = [](const char* of) {
    srf_engine::Context::Options o;
    o.name = o.network.name = of, o.network.host = "127.0.0.1", o.network.port = 0, o.network.announce = false, o.network.security = false;
    return o;
  };
  srf_engine::Context one(options("one")), two(options("two"));
  std::atomic<bool> silent{false};
  std::atomic<int> asked{0};
  std::vector<srf_engine::ServiceServer> servers;
  for (auto* robot : {&one, &two})
    servers.push_back(robot->services().create_service<String, String>("who", [&, robot](const String&) {
      for (++asked; silent;) std::this_thread::sleep_for(std::chrono::milliseconds(5));
      return String{robot->name()};
    }));
  auto o = options("viz");
  for (auto* robot : {&one, &two}) o.network.add_server("127.0.0.1", robot->peer_network()->port());
  srf_engine::Context viz(o);
  CHECK(wait_for([&] { return viz.services().owners("who").size() == 2; }));
  auto window = std::make_unique<srf_viz::qt::VizWindow>(viz);
  auto& node = window->model().node();
  std::string answers;
  for (const char* robot : {"two", "one", "two"}) {
    const srf_engine::net::detail::PublishTargetScope scope(srf_engine::net::app_named(robot));
    std::optional<String> answer;
    srf_viz::qt::run_in_background(window.get(), [&node] { return node.call_service<String, String>("who", {}); }, [&](std::optional<String> got, const std::string&) { answer = got; });
    CHECK(wait_for([&] { QCoreApplication::processEvents(); return answer.has_value(); }));
    if (answer) answers += answer->data + " ";
  }
  CHECK(answers == "two one two ");

  silent = true, asked = 0;
  std::atomic<int> failed{0};
  bool done = false;
  const srf_engine::net::detail::PublishTargetScope one_robot(srf_engine::net::app_named("one"));
  srf_viz::qt::run_in_background(window.get(), [&] {
    for (int i = 0; i < 2; ++i) try { (void)node.call_service<String, String>("who", {}); } catch (const std::exception&) { ++failed; }
    return true;
  }, [&](std::optional<bool>, const std::string&) { done = true; });
  CHECK(wait_for([&] { return asked == 1; }));
  const auto begin = std::chrono::steady_clock::now();
  window.reset();
  CHECK(std::chrono::steady_clock::now() - begin < std::chrono::seconds(1));
  CHECK(failed == 2 && asked == 1);  // 기다리던 것은 깼고, 다음 것은 보내지 않았다
  silent = false;
  QCoreApplication::processEvents();
  CHECK(!done);
  srf_engine::Context again;
  srf_viz::qt::VizWindow next(again);  // 다음 창은 다시 부른다
  srf_viz::qt::run_in_background(&next, [] { return true; }, [&](std::optional<bool>, const std::string&) { done = true; });
  CHECK(wait_for([&] { QCoreApplication::processEvents(); return done; }));
}

// 고른 App 의 것만 받고, 플러그인이 스스로 구독한 토픽도 켜진 것으로 보이고 끌 수 있다
TEST(model_receives_only_from_the_targets_and_switches_plugin_topics) {
  const auto options = [](const std::string& name, const srf_engine::Context* server) {
    srf_engine::Context::Options o;
    o.network.name = name, o.network.security = false, o.network.announce = false;
    if (server == nullptr) o.network.host = "127.0.0.1";
    else o.network.add_server("127.0.0.1", server->peer_network()->port());
    return o;
  };
  srf_engine::Context viz(options("viz", nullptr));
  srf_engine::Context pak(options("pak", &viz)), pa23(options("pa23", &viz));
  srf_engine::Node base(pak, "base"), other(pa23, "base");
  const auto speed = base.create_publisher<srf_engine::msgs::Twist>("plugin_speed");
  const auto speed2 = other.create_publisher<srf_engine::msgs::Twist>("plugin_speed");
  std::atomic<int> got{0};
  srf_viz::qt::VizModel model(viz);
  auto plugin = model.node().subscribe<srf_engine::msgs::Twist>("plugin_speed", [&](const srf_engine::msgs::Twist&) { ++got; });
  std::size_t from_pak = 9, from_pa23 = 9;
  const auto wanted = [&](std::size_t a, std::size_t b) {
    return wait_for([&] {
      (void)model.app_topic_rows();
      from_pak = pak.topics().subscription_count("plugin_speed"), from_pa23 = pa23.topics().subscription_count("plugin_speed");
      return from_pak == a && from_pa23 == b;
    });
  };
  const auto row = [&] {
    for (const auto& topic : model.topic_rows()) if (topic.topic == "plugin_speed") return topic;
    return srf_viz::qt::TopicRow{};
  };
  model.set_focus_robot("pak");
  model.select_no_targets();
  CHECK(wanted(1, 0));
  CHECK(wait_for([&] {
    (void)model.app_topic_rows();
    {
      const srf_engine::net::detail::PublishTargetScope robot({});  // 화면이 고른 App 앞으로가 아니라, 로봇이 내는 것처럼
      speed.publish(srf_engine::msgs::Twist{});
    }
    return row().subscribed && row().count > 0 && got > 0;
  }));
  model.set_topic_subscribed("plugin_speed", false);
  CHECK(wanted(0, 0) && !row().subscribed);
  model.set_topic_subscribed("plugin_speed", true);
  CHECK(wanted(1, 0) && row().subscribed);
  model.set_targeted("pa23", true);
  CHECK(wanted(1, 1));
  plugin.cancel();  // 플러그인이 그만 받으면 세는 것도 놓는다
  CHECK(wanted(0, 0));
}

TEST(left_side_lists_the_topics_of_the_chosen_apps_and_folds) {
  setenv("QT_QPA_PLATFORM", "offscreen", 0);
  QSettings("srf", "viz").clear();
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  const auto options = [](const std::string& name, const srf_engine::Context* server) {
    srf_engine::Context::Options o;
    o.network.name = name;
    o.network.security = false;
    o.network.announce = false;
    if (server == nullptr) o.network.host = "127.0.0.1";
    else o.network.add_server("127.0.0.1", server->peer_network()->port());
    return o;
  };
  srf_engine::Context viz(options("viz", nullptr));
  srf_engine::Context pak(options("pak", &viz)), pa23(options("pa23", &viz));
  srf_engine::Node base(pak, "base"), other(pa23, "base");
  const auto a = base.create_publisher<srf_engine::msgs::Twist>("only_pak");
  const auto b = other.create_publisher<srf_engine::msgs::Twist>("only_pa23");
  srf_viz::qt::VizWindow window(viz);
  const auto texts = [&] {
    std::string out;
    for (const auto* box : window.findChildren<srf_viz::qt::AppTopicsBox*>()) {
      if (box->isHidden()) continue;
      out += (box->findChild<QLabel*>("appFold")->text() + " " + box->findChild<QLabel*>("appName")->text()).toStdString() + "\n";
      for (const auto* line : box->findChildren<srf_viz::qt::TopicLine*>()) if (line->isVisibleTo(box)) out += line->topic().toStdString() + "\n";
    }
    return out;
  };
  const auto has = [&](const char* text) { return texts().find(text) != std::string::npos; };
  const auto wait = [&](auto pred) {
    for (int i = 0; i < 800 && !pred(); ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
      QCoreApplication::processEvents();
    }
    return pred();
  };
  window.model().set_focus_robot("pak");
  window.model().select_no_targets();
  CHECK(wait([&] { return has("▾ pak") && has("only_pak"); }));
  CHECK(!has("only_pa23"));
  window.model().set_targeted("pa23", true);
  CHECK(wait([&] { return has("▾ pa23") && has("only_pa23"); }));
  CHECK(has("only_pak"));
  for (auto* box : window.findChildren<srf_viz::qt::AppTopicsBox*>()) if (box->app() == "pa23") box->fold(true);
  CHECK(has("▸ pa23") && !has("only_pa23") && has("only_pak"));

  // the table in the views: a column per display with a switch, the first one is the check box of the list on the left
  window.add_display_tool("model"), window.add_display_tool("axes");
  const auto box = [&](const char* name) { return window.scene().findChild<QCheckBox*>(name); };
  CHECK(wait([&] { return box("pak/1") != nullptr && box("pa23/1") != nullptr; }));
  CHECK(window.scene().draws("model"));
  CHECK(wait([&] { return box("pak/16") != nullptr && box("pa23/16") != nullptr; }));  // TF of every App
  box("pak/1")->click();
  CHECK(!window.scene().draws("model") && window.scene().draws("scan") && !window.map_view().draws("model"));
  CHECK(wait([&] { return box("pak/1") != nullptr && !box("pak/1")->isChecked() && box("pa23/1")->isChecked(); }));
  box("pak/64")->click();
  CHECK(!window.map_view().draws("scan"));
  CHECK(wait([&] {
    for (const auto* one : window.findChildren<srf_viz::qt::AppTopicsBox*>()) if (one->app() == "pak") return !one->findChild<QCheckBox*>()->isChecked();
    return false;
  }));
}

// "나에게 붙여줘": 대상 고르기의 서버 줄 → 그 App 이 이 화면으로 붙어 온다. 주소를 적으면 붙지 못한 까닭이 나온다
TEST(target_picker_asks_an_app_to_connect_here) {
  setenv("QT_QPA_PLATFORM", "offscreen", 0);
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  srf_engine::Context::Options door, mine;
  door.network.name = "pak", door.network.host = "127.0.0.1", door.network.announce = false;
  srf_engine::App pak(nullptr, door);
  mine.network.name = "viz", mine.network.announce = false;
  mine.network.add_server("127.0.0.1", pak.context().peer_network()->port());
  srf_engine::Context viz(mine);
  srf_viz::qt::VizWindow window(viz);
  const auto wait = [](auto pred) {
    for (int i = 0; i < 800 && !pred(); ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
      QCoreApplication::processEvents();
    }
    return pred();
  };
  const auto says = [&](const char* text) {
    for (const auto* label : window.findChildren<QLabel*>()) if (label->text().contains(text)) return true;
    return false;
  };
  CHECK(wait([&] { return viz.peer_network()->peers().size() == 1; }));
  window.show();
  window.findChild<QToolButton*>("targetButton")->click();
  auto* menu = window.findChild<QWidget*>("targetMenu");
  CHECK(menu != nullptr && wait([&] { return menu->findChild<QPushButton*>("serverAsk") != nullptr; }));
  menu->findChild<QPushButton*>("serverAsk")->click();
  CHECK(wait([&] { return says("connected to this viz (127.0.0.1:"); }));
  CHECK(wait([&] {
    const auto links = pak.context().peer_network()->peers();
    return links.size() == 1 && links[0].endpoint == "127.0.0.1:" + std::to_string(viz.peer_network()->port());
  }));
  menu->findChild<QPushButton*>("serverAskOther")->click();
  int fields = 0;
  for (const auto* field : menu->findChildren<QLineEdit*>()) fields += field->isVisible();
  CHECK(fields == 2 && !menu->findChild<QCheckBox*>("serverKeep")->isVisible());  // 보안을 껐다: 공개키는 묻지 않는다
  menu->findChild<QLineEdit*>("serverAddress")->setText("127.0.0.1:1");
  menu->findChild<QPushButton*>("serverGo")->click();
  CHECK(wait([&] { return says("127.0.0.1:1: "); }));
}

// Follow (F) is one value for 2D and 3D: ticked in both tool lines. The map keeps the robot in the middle until it is dragged
TEST(follow_is_shared_by_2d_and_3d_and_ends_with_a_drag) {
  setenv("QT_QPA_PLATFORM", "offscreen", 0);
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  srf_engine::Context context;
  srf_viz::qt::VizWindow window(context);
  window.set_tab("2d");
  window.show();
  const auto ticked = [&] {
    int on = 0;
    for (const auto* box : window.findChildren<QCheckBox*>("follow")) on += box->isChecked();
    return on;
  };
  auto& map = window.map_view();
  CHECK(ticked() == 2 && map.follow() && window.scene().follow());
  const auto mouse = [&](QEvent::Type type, QPointF at, Qt::MouseButtons held) {
    QMouseEvent event(type, at, map.mapToGlobal(at), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, held, Qt::NoModifier);
    QApplication::sendEvent(&map, &event);
  };
  mouse(QEvent::MouseMove, {100, 100}, Qt::NoButton);
  mouse(QEvent::MouseButtonPress, {100, 100}, Qt::LeftButton);
  CHECK(ticked() == 2);  // moving over it and a click change nothing
  mouse(QEvent::MouseMove, {130, 100}, Qt::LeftButton);
  mouse(QEvent::MouseButtonRelease, {130, 100}, Qt::NoButton);
  CHECK(ticked() == 0 && !map.follow() && !window.scene().follow());
  QKeyEvent f(QEvent::KeyPress, Qt::Key_F, Qt::NoModifier, "f");
  QApplication::sendEvent(&map, &f);
  CHECK(ticked() == 2 && window.scene().follow());

  // while a goal is drawn the map stands still, though the robot drives: a tap has no direction
  srf_engine::msgs::TransformStamped body;
  body.header.frame_id = "map", body.child_frame_id = "base_link", body.transform.rotation.w = 1.0;
  body.transform.translation.x = 3.0;
  window.model().node().publish("tf_static", srf_engine::msgs::TFMessage{{body}}, srf_engine::QOS_TF_STATIC);
  CHECK(wait_for([&] { return window.model().tf_buffer().can_transform("map", "base_link"); }));
  std::optional<double> yaw;
  QObject::connect(&map, &srf_viz::qt::MapView2D::tool_pose, [&](double, double, double way) { yaw = way; });
  map.set_tool("goal");
  mouse(QEvent::MouseButtonPress, {100, 100}, Qt::LeftButton);
  for (int i = 0; i < 5; ++i) (void)map.grab();
  mouse(QEvent::MouseButtonRelease, {100, 100}, Qt::NoButton);
  CHECK(yaw && *yaw == 0.0);
}

// One map on the floor for all the Apps, a box of a plugin at the bottom right of both views, and what the table of Apps shows: columns of plugins, the line under a name, a layer that was switched off
TEST(floor_map_scene_control_and_columns_of_plugins) {
  setenv("QT_QPA_PLATFORM", "offscreen", 0);
  QSettings("srf", "viz").clear();
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  srf_engine::Context context;
  srf_viz::qt::VizWindow window(context);
  int made = 0;
  window.add_scene_control([&](QWidget* view) { return ++made, new QWidget(view); });
  CHECK(made == 2);

  auto& map = window.map_view();
  map.resize(400, 300);
  map.set_enabled("grid", false);
  const auto floor = QColor(150, 160, 172).rgb();  // a free cell
  const auto painted = [&] {
    const QImage image = map.grab().toImage();
    for (int y = 0; y < image.height(); y += 4)
      for (int x = 0; x < image.width(); x += 4)
        if (image.pixel(x, y) == floor) return true;
    return false;
  };
  CHECK(!painted());
  auto grid = std::make_shared<srf_engine::msgs::OccupancyGrid>();
  grid->info.width = grid->info.height = 40, grid->info.resolution = 0.05, grid->info.origin.position = {-1.0, -1.0, 0.0};
  grid->data.assign(1600, 0);
  window.model().set_floor_map(srf_viz::qt::FloorMap{"", grid});
  CHECK(painted());
  window.model().set_floor_map(srf_viz::qt::FloorMap{"nobody", grid});  // the map of an App that has none
  CHECK(!painted());
  window.model().set_floor_map(std::nullopt);
  CHECK(!painted());

  using srf_viz::qt::AppOverlays;
  auto& overlays = *window.app_overlays();
  CHECK(!overlays.has_column(AppOverlays::kMarkers) && overlays.note("a").text.isEmpty());
  overlays.add_column(AppOverlays::kMarkers);
  overlays.set_note([](const std::string& one) { return AppOverlays::Note{QString::fromStdString(one), "same"}; });
  CHECK(overlays.has_column(AppOverlays::kMarkers) && !overlays.has_column(AppOverlays::kPoints) && overlays.note("a").text == "a");
  overlays.choose("a", AppOverlays::kMarkers, false);
  const AppOverlays again(window.model());  // the next start
  CHECK(!again.chosen("a", AppOverlays::kMarkers) && again.chosen("a", AppOverlays::kScan) && again.chosen("b", AppOverlays::kMarkers));
}

// The switches above the views: the grid by the viewer, the others by the plugins that ask for them (as in the web). 2D and 3D share them and they are kept
TEST(displays_are_switched_in_the_tool_lines) {
  setenv("QT_QPA_PLATFORM", "offscreen", 0);
  QSettings("srf", "viz").clear();
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  srf_engine::Context context, later;  // two runs of the viewer
  const auto display = [](const srf_viz::qt::VizWindow& window, const char* key) { return window.findChild<QAction*>(QString("displays/") + key); };
  {
    srf_viz::qt::VizWindow window(context);
    CHECK(display(window, "grid") != nullptr && display(window, "scan") == nullptr);
    for (const char* key : {"scan", "scan", "collision"}) window.add_display_tool(key);
    auto* scan = display(window, "scan");
    CHECK(scan->isChecked() && !display(window, "collision")->isChecked());
    int lines = 0;
    for (const auto* line : window.findChildren<srf_viz::qt::ToolLine*>())
      for (const auto* button : line->findChildren<QToolButton*>()) lines += button->defaultAction() == scan ? 1 : 0;
    CHECK(lines == 2);
    scan->trigger();
    CHECK(!window.scene().enabled("scan") && !window.map_view().enabled("scan"));
    CHECK(window.scene().enabled("plan"));  // no switch: drawn while its topic is subscribed
    window.add_display_tool("cloud", "srf-viz.common.scan");  // what a plugin draws itself: on at first
    CHECK(window.scene().enabled("cloud"));
    display(window, "cloud")->trigger();
    auto* control = new QLabel("plugin");
    window.add_3d_control(control);  // before the point size, in its line
    CHECK(control->parentWidget() == window.scene().findChild<QSlider*>("pointSize")->parentWidget()->parentWidget());
  }
  srf_viz::qt::VizWindow window(later);
  CHECK(window.scene().enabled("scan"));  // nobody asked for the switch: what was kept does not hide it for good
  window.add_display_tool("cloud", "srf-viz.common.scan");
  CHECK(!window.scene().enabled("cloud"));
  window.add_display_tool("scan");
  CHECK(!window.scene().enabled("scan"));
}

TEST(topic_picker_lists_remembers_and_says_what_is_missing) {
  setenv("QT_QPA_PLATFORM", "offscreen", 0);
  QSettings("srf", "viz").remove("topics/test.imu");
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  srf_engine::Context context;
  srf_engine::Node node(context, "phone");
  const auto imu = node.create_publisher<srf_engine::msgs::Imu>("phone/imu");
  srf_viz::qt::VizModel model(context);
  const srf_viz::qt::TopicPickerSpec spec{"imu", "sensor_msgs/Imu", "imu/none", "test.imu"};
  const auto wait = [](const srf_viz::qt::TopicPicker& picker, bool wanted) {
    for (int i = 0; i < 300 && picker.available() != wanted; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
      QCoreApplication::processEvents();
    }
    return picker.available() == wanted;
  };
  {
    srf_viz::qt::TopicPicker picker(model, spec);
    CHECK(picker.topic() == "imu/none");
    CHECK(wait(picker, false));  // 기본 이름을 내는 곳이 없다
    auto* box = picker.findChild<QComboBox*>();
    CHECK(box->findData("phone/imu") >= 0 && box->findData("imu/none") >= 0);
    QString heard;
    QObject::connect(&picker, &srf_viz::qt::TopicPicker::changed, [&](const QString& topic) { heard = topic; });
    picker.choose("phone/imu");
    CHECK(heard == "phone/imu" && picker.available() == true);
  }
  {
    srf_viz::qt::TopicPicker picker(model, spec);
    CHECK(picker.topic() == "phone/imu");  // 고른 것이 기본 이름을 이긴다
    CHECK(wait(picker, true));
    picker.choose("");
    CHECK(picker.topic() == "imu/none");
  }
  CHECK(!QSettings("srf", "viz").contains("topics/test.imu"));  // 기본으로 돌리면 남기지 않는다
}

TEST(qt_tr_uses_the_table) {
  setenv("QT_QPA_PLATFORM", "offscreen", 0);
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  srf_viz::qt::Translator::install();
  CHECK(QObject::tr("srf-viz.topic_picker.topic").arg("imu") == "Topic: imu");
  srf_viz::i18n::set_language("ko");
  CHECK(QObject::tr("srf-viz.topic_picker.topic").arg("imu") == QString::fromUtf8("토픽: imu") && QObject::tr("no such text") == "no such text");
  srf_viz::i18n::set_language("en");
}

// 머리 줄의 언어 칸: 이미 떠 있는 창의 글이 그 자리에서 바뀌고 기억된다. 데이터 · 그 사이 다른 글을 쓴 칸은 그대로
// [ · ] 로 좌 · 우 접기 (웹 · 터미널과 같은 키). 두 번 누르면 돌아온다
TEST(window_bracket_keys_fold_the_sides) {
  setenv("QT_QPA_PLATFORM", "offscreen", 0);
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  srf_engine::Context context;
  srf_viz::qt::VizWindow window(context);
  for (const auto& [key, setting] : {std::pair{"[", "hide_left"}, {"]", "hide_right"}}) {
    QAction* found = nullptr;
    for (QAction* action : window.actions())
      if (action->shortcuts().contains(QKeySequence(key))) found = action;
    CHECK(found != nullptr);
    if (!found) continue;
    const auto hidden = [&] { return QSettings("srf", "viz").value(setting, false).toBool(); };
    const bool before = hidden();
    found->trigger();
    CHECK(hidden() != before);
    found->trigger();
    CHECK(hidden() == before);
  }
}

TEST(window_changes_the_language_on_the_spot) {
  setenv("QT_QPA_PLATFORM", "offscreen", 0);
  QSettings settings("srf", "viz");
  const QVariant before = settings.value("language");
  int argc = 1;
  char name[] = "srf_viz_qt_tests";
  char* argv[] = {name};
  QApplication app(argc, argv);
  {
    srf_engine::Context context;
    srf_viz::qt::VizWindow window(context);
    auto* tabs = window.findChild<QTabWidget*>("view-panel");
    auto* language = window.findChild<QComboBox*>("language");
    auto* status = srf_viz::qt::say(new QLabel(&window), "srf-viz.common.map");
    status->setText("robot_1");
    CHECK(language != nullptr && language->currentText() == "EN" && window.findChild<QLabel*>("connection") != nullptr);
    window.set_connection_status(true, "");
    language->setCurrentIndex(language->findData("ko"));
    emit language->activated(language->currentIndex());
    CHECK(tabs->tabText(0) == "2D");
    CHECK(window.findChild<QLabel*>("hint")->text().startsWith(QString::fromUtf8("끌기")) || window.findChild<QLabel*>("hint")->text().startsWith(QString::fromUtf8("왼쪽 끌기")));
    CHECK(window.findChild<QToolButton*>("targetButton")->toolTip() == QObject::tr("srf-viz.viz_window.choose_the_targets_robots_that"));
    CHECK(status->text() == "robot_1");
    CHECK(QSettings("srf", "viz").value("language").toString() == "ko");
  }
  srf_viz::i18n::set_language("en");
  if (before.isValid()) settings.setValue("language", before);
  else settings.remove("language");
}
