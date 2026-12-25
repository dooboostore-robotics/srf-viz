#pragma once
// 모든 명령의 출구 (Gateway). 발행 · 서비스 호출 · 그 밖의 막히는 일을 한 곳에서.
// publish · call 은 기준 ★ 로봇에게만 (목표 · initialpose · 경유점 · 지도 복사 …), publish_targets · call_targets 는 대상 모두에게
//   (텔레옵 · 정지 · 내비 취소 · SLAM 시작/정지 · 지도 load/unload · 충돌 토글). 로봇이 없으면 둘 다 모두에게. 서비스 호출은 작업 스레드에서 돌고 결과는 Task 로 화면 스레드에 온다.
//   bus.publish("initialpose", pose);
//   bus.call<TriggerRequest, TriggerResponse>("map_save", {}).then(lifetime_.guard(), [](auto& r) { ... });
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "srf_engine/context.hpp"
#include "srf_engine/net/origin.hpp"
#include "srf_engine/node.hpp"
#include "srf_engine/qos.hpp"
#include "srf_viz/core/dispatcher.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/core/promise.hpp"
#include "srf_viz/core/task.hpp"
#include "srf_viz/core/worker.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

class Bus {
 public:
  Bus(srf_engine::Context& context, Dispatcher& dispatcher, Robots& robots, std::size_t threads = 2,
      const std::string& node_name = "viz_bus");
  // 도는 작업이 끝나길 기다린다 (서비스 시간 제한까지)
  ~Bus();
  Bus(const Bus&) = delete;
  Bus& operator=(const Bus&) = delete;

  // 보는 로봇에게 (없으면 모두)
  template <class T>
  void publish(const std::string& topic, const T& message, srf_engine::QoS qos = srf_engine::QOS_COMMAND) {
    publish_filtered(topic, message, qos, robots_.target());
  }
  // 대상 모두에게
  template <class T>
  void publish_targets(const std::string& topic, const T& message, srf_engine::QoS qos = srf_engine::QOS_COMMAND) {
    publish_filtered(topic, message, qos, srf_engine::net::apps_named(robots_.targets()));
  }
  // 정한 로봇들에게 (비면 보는 로봇)
  template <class T>
  void publish_to(const std::vector<std::string>& names, const std::string& topic, const T& message,
                  srf_engine::QoS qos = srf_engine::QOS_COMMAND) {
    if (names.empty()) return publish(topic, message, qos);
    publish_filtered(topic, message, qos, srf_engine::net::apps_named(names));
  }

  // 서비스 호출 (보는 로봇의 서비스)
  template <class Req, class Res>
  Task<Res> call(const std::string& service, Req request) {
    auto filter = robots_.target();
    srf_engine::Context& context = context_;
    return run([&context, service, request = std::move(request), filter] {
      return context.services().call<Req, Res>(service, request, filter);
    });
  }

  // 대상 모두에게 차례로 부른다 (작업 하나). 로봇마다 응답 또는 오류 — 한 로봇이 실패해도 나머지는 부른다
  template <class Res>
  struct TargetReply {
    std::string name;  // "" = 로봇 없음 (모두)
    std::optional<Res> value;
    std::string error;
  };
  template <class Req, class Res>
  Task<std::vector<TargetReply<Res>>> call_targets(const std::string& service, Req request) {
    auto filters = robots_.target_filters();
    srf_engine::Context& context = context_;
    return run([&context, service, request = std::move(request), filters] {
      std::vector<TargetReply<Res>> out;
      for (const auto& filter : filters) {
        TargetReply<Res> reply{filter.any() ? std::string() : filter.entries().front().name, std::nullopt, {}};
        try {
          reply.value = context.services().call<Req, Res>(service, request, filter);
        } catch (const std::exception& e) {
          reply.error = srf_engine::i18n::local_message(e);
        }
        out.push_back(std::move(reply));
      }
      return out;
    });
  }

  // 그 밖의 막히는 일. work() 가 던진 예외는 Result 의 error 가 된다
  // 값이 없는 일 (void) 은 Task<Unit>
  template <class Work, class Raw = std::invoke_result_t<Work&>,
            class R = std::conditional_t<std::is_void_v<Raw>, Unit, Raw>>
  Task<R> run(Work work) {
    auto promise = std::make_shared<Promise<R>>(dispatcher_);
    Task<R> task = promise->task();
    worker_.submit([promise, work = std::move(work)]() mutable {
      try {
        if constexpr (std::is_void_v<Raw>) {
          work();
          promise->resolve(Unit{});
        } else {
          promise->resolve(work());
        }
      } catch (const std::exception& e) {
        promise->reject(srf_engine::i18n::local_message(e));
      } catch (...) {
        promise->reject(tr("srf-viz.bus.unknown_error"));
      }
    });
    return task;  // submit 이 거절되면 promise 가 사라지며 "취소됨" 으로 끝난다
  }

  [[nodiscard]] srf_engine::Node& node() { return node_; }
  [[nodiscard]] Robots& robots() { return robots_; }

 private:
  template <class T>
  void publish_filtered(const std::string& topic, const T& message, srf_engine::QoS qos, const srf_engine::net::AppFilter& to) {
    if (to.any()) {
      node_.publish(topic, message, qos);
    } else {
      node_.publish(topic, message, qos, to);
    }
  }

  srf_engine::Context& context_;
  Dispatcher& dispatcher_;
  Robots& robots_;
  srf_engine::Node node_;
  Worker worker_;  // 마지막에 — 먼저 사라지며 도는 일을 기다린다
};

}  // namespace srf_viz::core
