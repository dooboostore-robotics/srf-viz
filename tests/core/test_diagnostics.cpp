// 진단 모델: 직접 모음 · agg · toplevel 신선도 규칙, 노드마다 낸 배열을 놓치지 않음, 로봇별 묶음 · 보는 로봇 거르기
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <thread>

#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_viz/core/models/diagnostics/diagnostics_model.hpp"
#include "srf_viz/core/models/diagnostics/robot_diagnostics.hpp"
#include "srf_viz/core/queue_dispatcher.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/core/store.hpp"
#include "support/check.hpp"

using namespace srf_viz::core;
using namespace std::chrono_literals;
namespace msgs = srf_engine::msgs;

namespace {

msgs::DiagnosticStatus status(const std::string& name, int level, const std::string& message = {}) {
  msgs::DiagnosticStatus s;
  s.name = name;
  s.level = static_cast<std::int8_t>(level);
  s.message = message;
  s.values = {{"k", "v"}};
  return s;
}

msgs::DiagnosticArray array(std::vector<msgs::DiagnosticStatus> statuses) {
  msgs::DiagnosticArray a;
  a.status = std::move(statuses);
  return a;
}

template <class Pred>
bool pump_until(QueueDispatcher& dispatcher, Pred pred, std::chrono::milliseconds limit = 2000ms) {
  const auto end = std::chrono::steady_clock::now() + limit;
  while (std::chrono::steady_clock::now() < end) {
    dispatcher.drain();
    if (pred()) return true;
    std::this_thread::sleep_for(2ms);
  }
  dispatcher.drain();
  return pred();
}

const DiagnosticsRow* find_row(const std::vector<DiagnosticsGroup>& groups, const std::string& robot, const std::string& name) {
  for (const auto& g : groups) {
    if (g.robot != robot) continue;
    for (const auto& r : g.rows) {
      if (r.name == name) return &r;
    }
  }
  return nullptr;
}

}  // namespace

TEST(diagnostics_raw_merges_and_goes_stale) {
  RobotDiagnostics d;
  const auto t0 = std::chrono::steady_clock::now();
  d.add_raw(array({status("motor", 0), status("lidar", 1, "느림")}), t0);
  d.add_raw(array({status("camera", 2)}), t0 + 10s);  // 다른 노드의 배열 — 합쳐진다
  auto rows = d.rows("pak", t0 + 10s);
  CHECK(rows.size() == 3 && rows[0].name == "camera" && rows[1].name == "lidar" && rows[2].name == "motor");  // 이름순
  CHECK(rows[1].level == DiagnosticsRow::kWarn && rows[1].robot == "pak" && rows[1].message == "느림");
  CHECK(d.source(t0).label() == "collected here");
  rows = d.rows("pak", t0 + 16s);  // motor · lidar 는 16 s 째 소식 없음 → STALE, camera 는 6 s
  CHECK(rows[0].level == DiagnosticsRow::kError && rows[1].level == DiagnosticsRow::kStale && rows[2].level == DiagnosticsRow::kStale);
}

TEST(diagnostics_raw_forgets_a_node_that_ended) {
  srf_engine::Context context;
  QueueDispatcher dispatcher;
  Robots robots(context, dispatcher);
  Store store(context, dispatcher, robots);
  DiagnosticsModel model(store, robots);
  auto node = std::make_unique<srf_engine::Node>(context, "driver", std::map<std::string, srf_engine::ParamValue>{{"node_diagnostics_period", 0.0}});
  node->publish(srf_engine::DIAGNOSTICS_TOPIC_NAME, array({status("lidar", 0)}));
  CHECK(pump_until(dispatcher, [&] { return find_row(model.groups(), "", "lidar"); }));
  node.reset();  // 정상으로 끝나면 DIAGNOSTIC_OFF 를 낸다: OK 로도 STALE 로도 남지 않는다
  CHECK(pump_until(dispatcher, [&] { return !find_row(model.groups(), "", "lidar"); }));
}

TEST(diagnostics_web_panel_knows_the_same_off_text) {  // JS 는 엔진의 상수를 못 읽어 글을 따로 적는다: 어긋나면 여기서 안다
  std::ifstream file(std::filesystem::path(__FILE__).parent_path() / "../../plugins/diagnostics/web/www/plugins/diagnostics.js");
  const std::string js((std::istreambuf_iterator<char>(file)), {});
  CHECK(js.find(std::string("'") + srf_engine::DIAGNOSTIC_OFF + "'") != std::string::npos);
}

TEST(diagnostics_agg_groups_while_fresh_then_falls_back) {
  RobotDiagnostics d;
  const auto t0 = std::chrono::steady_clock::now();
  d.add_raw(array({status("raw_only", 0)}), t0);
  d.set_aggregated(array({status("/Sensors", 1), status("/Sensors/lidar", 1, "느림"), status("/Sensors/camera", 0), status("/Motors", 0)}), t0);
  auto rows = d.rows("", t0 + 1s);
  CHECK(d.source(t0 + 1s).label() == "agg");
  CHECK(rows.size() == 4);
  CHECK(rows[0].name == "Sensors" && rows[0].depth == 0 && rows[0].group);
  CHECK(rows[1].name == "lidar" && rows[1].depth == 1 && !rows[1].group && rows[1].path == "/Sensors/lidar");
  CHECK(rows[3].name == "Motors" && !rows[3].group);  // 자식 없는 그룹은 개수에 든다
  CHECK(rows[1].key() != rows[0].key());
  rows = d.rows("", t0 + 6s);  // agg 가 5 s 넘게 안 왔다 → 직접 모음
  CHECK(d.source(t0 + 6s).label() == "collected here" && rows.size() == 1 && rows[0].name == "raw_only");
  CHECK(!d.toplevel(t0));
  d.set_toplevel(status("toplevel", 2), t0);
  CHECK(d.toplevel(t0 + 4s) == 2);
  CHECK(!d.toplevel(t0 + 5s));
  CHECK(std::string(DiagnosticsRow::level_name(3)) == "STALE" && DiagnosticsRow::level_tone(1) == Tone::Warn);
}

TEST(diagnostics_model_keeps_every_array_and_filters_by_focus) {
  srf_engine::Context context;
  QueueDispatcher dispatcher;
  Robots robots(context, dispatcher);
  Store store(context, dispatcher, robots);
  DiagnosticsModel model(store, robots);
  int changes = 0;
  Connection c = model.changed.connect([&] { ++changes; });

  // 한 App 의 두 노드가 같은 화면 한 바퀴 안에 낸다 — 몰아 받는 changed 에서도 둘 다 남아야 한다
  srf_engine::Node a(context, "node_a", {{"node_diagnostics_period", 0.0}});
  srf_engine::Node b(context, "node_b", {{"node_diagnostics_period", 0.0}});
  a.publish(srf_engine::DIAGNOSTICS_TOPIC_NAME, array({status("alpha", 0)}));
  b.publish(srf_engine::DIAGNOSTICS_TOPIC_NAME, array({status("beta", 1)}));
  CHECK(pump_until(dispatcher, [&] { return find_row(model.groups(), "", "alpha") && find_row(model.groups(), "", "beta"); }));
  CHECK(changes > 0);

  // 원격 로봇 둘 (출처를 정해 넣는다 — Store 의 구독 콜백이 하는 일)
  auto& raw = store.topic<msgs::DiagnosticArray>(srf_engine::DIAGNOSTICS_TOPIC_NAME);
  raw.accept("pak", array({status("motor", 2, "과열")}));
  raw.accept("pa23", array({status("motor", 0)}));
  dispatcher.drain();
  auto groups = model.groups();
  CHECK(groups.size() == 3 && groups[0].robot.empty() && groups[0].label == "this app" && groups[1].robot == "pa23" && groups[2].robot == "pak");
  CHECK(find_row(groups, "pak", "motor")->level == DiagnosticsRow::kError && find_row(groups, "pa23", "motor")->level == DiagnosticsRow::kOk);
  auto s = model.summary();
  CHECK(s.total >= 4 && s.warn >= 1 && s.error == 1);

  robots.set_focus("pak");  // 보는 로봇 + 이 App 만
  groups = model.groups();
  CHECK(groups.size() == 2 && groups[0].robot.empty() && groups[1].robot == "pak");
  CHECK(!find_row(groups, "pa23", "motor"));

  // agg · toplevel 도 로봇별
  store.topic<msgs::DiagnosticArray>(srf_engine::DIAGNOSTICS_AGG_TOPIC_NAME).accept("pak", array({status("/Base", 0), status("/Base/motor", 0)}));
  store.topic<msgs::DiagnosticStatus>(srf_engine::DIAGNOSTICS_TOPLEVEL_STATE_TOPIC_NAME).accept("pak", status("toplevel", 0));
  dispatcher.drain();
  groups = model.groups();
  CHECK(groups[1].source == "agg" && groups[1].toplevel == 0 && groups[1].rows.size() == 2 && groups[1].rows[0].group);
  CHECK(groups[0].source == "collected here" && !groups[0].toplevel);
}
