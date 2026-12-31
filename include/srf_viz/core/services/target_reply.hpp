#pragma once
// 대상 하나의 답: 값 또는 오류. 한 로봇이 실패해도 나머지에게는 간다
#include <exception>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "srf_engine/net/app_filter.hpp"
#include "srf_engine/util/i18n/error.hpp"

namespace srf_viz::core {

template <class T>
struct TargetReply {
  std::string name;  // "" = 로봇 없음 (모두)
  std::optional<T> value;
  std::string error;
};

// 대상마다 차례로 ask(filter). 막힌다: 작업 스레드에서
template <class T, class Ask>
std::vector<TargetReply<T>> ask_each(const std::vector<srf_engine::net::AppFilter>& targets, const Ask& ask) {
  std::vector<TargetReply<T>> out;
  for (const auto& to : targets) {
    TargetReply<T> reply{to.any() ? std::string() : to.entries().front().name, std::nullopt, {}};
    try {
      reply.value = ask(to);
    } catch (const std::exception& e) {
      reply.error = srf_engine::i18n::local_message(e);
    }
    out.push_back(std::move(reply));
  }
  return out;
}

}  // namespace srf_viz::core
