#pragma once
// E-STOP of the connected robots, for the three viewers, in the window that chooses the apps. Press stops one robot or all of them, whole and at once, whichever
//   are chosen as targets; only a person resets them, one by one.
//   A press on one robot is for that app (its id), and also for one of the same name that starts within the next 10 s: the same robot after a restart.
//   A press on all also reaches every robot that starts within the next 10 s. Stopping one robot too many is the safe mistake.
//   A reset names the press that the person saw (hardware/e_stop_press): the robot refuses it when somebody pressed again meanwhile.
//   Two buttons, one stop: "E-STOP" sends EStop::ReleaseTorque (0), "E-PAUSE" sends EStop::HoldTorque (1: stands still with its torque on).
//   A robot has an E-STOP when it offers hardware/e_stop_trigger. It tells its state in hardware/e_stop_level ("" off, "0", "1") every 0.5 s; a robot that has gone
//   silent (no power, no network) is shown as unknown with the last state, never as off.
//   Every robot is called on its own thread: one that does not answer does not hold up the others. All functions: from any thread, none blocks.
#include <atomic>
#include <chrono>
#include <cstdint>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "srf_engine/context.hpp"
#include "srf_engine/hardware/hardware.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_viz/core/tone.hpp"

namespace srf_viz::core {

class EStopModel {
 public:
  using Clock = std::chrono::steady_clock;
  using EStop = srf_engine::hardware::EStop;
  static constexpr double kSilentSec = 2.0;
  static constexpr double kAskAppsSec = 10.0;

  struct Row {
    std::uint64_t id = 0;
    std::string name, label;  // label: "name#id"
    std::string press;       // the name of its last press, for reset()
    std::string text;        // what a person reads: "on", "unknown (last: on, 12 s ago)", "no answer ..."
    Tone tone = Tone::Good;
    bool on = false;         // on for certain
    std::optional<EStop> level;  // the last that it told; empty: off
    bool unknown = false;    // silent
    bool resettable = false;
    bool alarm = false;      // text is worth showing
    bool reachable = true;   // false: nothing to press. It has an E-STOP that the apps between do not relay to this viewer, or it did not say, or none
    bool none = false;       // it said what it offers, and there is no E-STOP. An app without a row: not known yet
  };

  explicit EStopModel(srf_engine::Context& context);
  ~EStopModel();
  EStopModel(const EStopModel&) = delete;
  EStopModel& operator=(const EStopModel&) = delete;

  bool press(std::uint64_t id, EStop level = EStop::ReleaseTorque);  // false: no such robot (gone, or without an E-STOP)
  void press_all(EStop level = EStop::ReleaseTorque);
  bool reset(std::uint64_t id, const std::string& press);  // press: of the row that the person saw. false: no such robot

  [[nodiscard]] std::vector<Row> rows(Clock::time_point now = Clock::now());
  void tick(Clock::time_point now = Clock::now());  // twice a second while nobody asks for rows(): presses the robots that start within the 10 s
  // What a press on these robots does ("Stops pak#1a2b3c, pa23#4d5e6f: ..."): the tooltip of the button
  [[nodiscard]] static std::string what_it_stops(const std::vector<Row>& rows, EStop level = EStop::ReleaseTorque);
  // The end of the line of an app in a list with one line per name (Qt, terminal). Two robots with one name share the line: E-STOP is for both, the reset for one
  struct Cell {
    std::vector<std::uint64_t> ids;  // to press. Empty: the app has no E-STOP, or (with a text) nobody knows yet or it cannot be reached
    std::string text;                // "" while there is nothing to tell
    Tone tone = Tone::Normal;
    std::uint64_t reset = 0;         // 0: nothing to reset
    std::string press;               // for reset()
    std::optional<EStop> on;         // the button that is lit: of the robot of reset
    std::string tooltip, pause_tooltip;
  };
  [[nodiscard]] static Cell cell(const std::vector<Row>& rows, const std::string& name);

 private:
  enum class Asked { Nothing, Press, Pause, Reset };
  struct Robot {
    std::string name, press;
    bool has_service = false;  // offered hardware/e_stop_trigger at least once (a replayed recording publishes the topic but has no E-STOP)
    bool heard = false;
    std::optional<EStop> level;
    Clock::time_point at{};    // last heard
    Asked asked = Asked::Nothing;
    std::string error;
    bool answered = false;     // error is what the robot said, not that it said nothing
    Clock::time_point error_at{};
  };

  // An app whose hardware/e_stop_trigger does not reach this viewer
  struct Other {
    bool asking = false;
    bool out_of_reach = false;  // but it has one
    bool answered = false;      // it said what it offers
    bool unknown = false;       // it was asked and did not say
    Clock::time_point asked{};
  };

  [[nodiscard]] static bool silent(const Robot& robot, Clock::time_point now);
  void look_for_robots(Clock::time_point now = Clock::now());  // mutex_ held
  [[nodiscard]] std::string label(std::uint64_t id) const;
  void look_for_others(Clock::time_point now);  // mutex_ held
  void call(std::uint64_t id, Asked what, const std::string& press = {});  // mutex_ held

  srf_engine::Context& context_;
  std::mutex mutex_;
  std::map<std::uint64_t, Robot> robots_;
  std::map<std::uint64_t, Other> others_;
  struct Pressed {
    Clock::time_point at{};
    std::set<std::uint64_t> called;
  };
  // In the last 10 s. Each level has its own: an E-PAUSE does not take the place of the E-STOP that a robot has not got yet
  std::map<std::pair<std::string, EStop>, Pressed> pressed_;  // by name
  std::map<EStop, Pressed> pressed_all_;                      // for every robot
  std::atomic<bool> closing_{false};  // ends the questions of look_for_others; a press or a reset is never cut short
  std::vector<std::future<void>> calls_;
  std::shared_ptr<srf_engine::Strand> line_;  // the destructor waits here for a running callback
  srf_engine::Subscription<srf_engine::msgs::String> states_;
  srf_engine::Subscription<srf_engine::msgs::String> presses_;
};

}  // namespace srf_viz::core
