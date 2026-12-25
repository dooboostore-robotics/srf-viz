// 로그 모델 단위 시험: LogBuffer (고리) · LogFilter (수준 · 로봇) · LogModel (rosout 받기 · 로봇별 안 본 경고).
#include <chrono>
#include <cstdint>
#include <string>
#include <thread>

#include "srf_engine/context.hpp"
#include "srf_engine/log/log.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/net/origin.hpp"
#include "srf_engine/node.hpp"
#include "srf_viz/core/models/log/log_model.hpp"
#include "srf_viz/core/queue_dispatcher.hpp"
#include "srf_viz/core/store.hpp"
#include "support/check.hpp"

using namespace srf_viz::core;
using namespace std::chrono_literals;

namespace {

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

class AsRobot {
 public:
  AsRobot(std::uint64_t id, const std::string& name) : saved_(srf_engine::net::detail::receiving_origin()) {
    srf_engine::net::detail::remember_app(id, name);
    srf_engine::net::detail::receiving_origin() = id;
  }
  ~AsRobot() { srf_engine::net::detail::receiving_origin() = saved_; }

 private:
  std::uint64_t saved_;
};

srf_engine::msgs::Log log_line(int level, const std::string& msg) {
  srf_engine::msgs::Log log;
  log.level = static_cast<std::int8_t>(level);
  log.name = "t";
  log.msg = msg;
  return log;
}

LogEntry entry(int level, const std::string& origin) { return {log_line(level, "m"), origin}; }

}  // namespace

TEST(log_buffer_drops_oldest_when_full) {
  LogBuffer buffer(3);
  for (int i = 0; i < 5; ++i) buffer.push({log_line(20, std::to_string(i)), ""});
  CHECK(buffer.entries().size() == 3);
  CHECK(buffer.entries().front().log.msg == "2" && buffer.entries().back().log.msg == "4");
}

TEST(log_filter_level_keys_and_robot) {
  CHECK(LogFilter::from_key("w") == LogFilter::Level::Warn);
  CHECK(!LogFilter::from_key("x"));
  CHECK(LogFilter::label(LogFilter::Level::Error) == "ERROR and above");
  CHECK(LogFilter::choices().size() == 4);
  LogFilter filter;
  CHECK(filter.accepts(entry(10, "pak"), ""));
  filter.set_level(LogFilter::Level::Warn);
  CHECK(!filter.accepts(entry(20, "pak"), ""));
  CHECK(filter.accepts(entry(40, "pak"), ""));
  CHECK(filter.accepts(entry(30, "pak"), "pak"));
  CHECK(!filter.accepts(entry(30, "pa23"), "pak"));
}

TEST(log_model_receives_rosout_per_robot_and_counts_unseen) {
  srf_engine::Context context;
  QueueDispatcher dispatcher;
  Robots robots(context, dispatcher);
  Store store(context, dispatcher, robots);
  srf_engine::Node robot(context, "robot", {{"node_diagnostics_period", 0.0}});
  LogModel model(store, 5);
  const auto mine = [&] {
    std::size_t n = 0;
    for (const auto& e : model.buffer().entries()) n += e.log.name == "t" ? 1 : 0;
    return n;
  };
  robot.publish(srf_engine::ROSOUT_TOPIC_NAME, log_line(20, "local info"));
  robot.publish(srf_engine::ROSOUT_TOPIC_NAME, log_line(40, "local error"));
  {
    AsRobot pak(9101, "pak");
    robot.publish(srf_engine::ROSOUT_TOPIC_NAME, log_line(30, "pak warn"));
  }
  CHECK(pump_until(dispatcher, [&] { return mine() == 3; }));
  CHECK(model.unseen().at("").errors == 1 && model.unseen().at("pak").warnings == 1);
  CHECK(model.unseen_total().errors == 1 && model.unseen_total().warnings == 1);
  CHECK(robots.names() == (std::vector<std::string>{"pak"}) && robots.focus() == "pak");  // rosout 을 낸 App 도 App — 첫 App 이 ★
  model.filter().set_level(LogFilter::Level::Warn);
  robots.set_focus("");  // ★ 없음 = 모든 App
  CHECK(model.visible().size() == 2);
  robots.set_focus("pak");
  CHECK(model.visible().size() == 1 && model.visible().front()->log.msg == "pak warn");
  model.mark_seen();
  CHECK(model.unseen().empty());
  for (int i = 0; i < 7; ++i) robot.publish(srf_engine::ROSOUT_TOPIC_NAME, log_line(20, "n" + std::to_string(i)));
  CHECK(pump_until(dispatcher, [&] { return !model.buffer().entries().empty() && model.buffer().entries().back().log.msg == "n6"; }));
  CHECK(model.buffer().entries().size() == 5);  // 고리
}
