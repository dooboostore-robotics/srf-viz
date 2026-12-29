#pragma once
// 형식을 이름으로만 아는 토픽 하나를 형식 없이 구독한다 (net::find_topic_type 의 코덱). 로봇별 빈도 · 크기 · 개수 · 마지막 JSON.
// 크기 · JSON 은 로봇의 노드마다 kSampleEvery 에 한 번만 만든다 (빠르고 큰 토픽에서도 가볍게). changed 는 SlotBase 처럼 몰아서 한 번.
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "srf_viz/core/slot_base.hpp"

namespace srf_engine {
class Context;
namespace detail {
class SubscriptionBase;
}
namespace net {
struct TopicType;
}
}  // namespace srf_engine

namespace srf_viz::core {

class TopicProbe final : public SlotBase {
 public:
  using Clock = std::chrono::steady_clock;
  static constexpr std::chrono::milliseconds kSampleEvery{100};  // 초당 10 번

  struct Sample {
    double hz = 0.0;
    std::uint64_t count = 0;
    std::size_t bytes = 0;  // 마지막으로 잰 메시지의 직렬화 크기
    std::string json;       // 마지막으로 잰 메시지 (to_json 이 없으면 "")
    std::optional<double> age;
  };

  // Factory Method: 구독 콜백이 약한 참조를 쥐어야 해서 shared_ptr 로만 만든다
  [[nodiscard]] static std::shared_ptr<TopicProbe> open(srf_engine::Context& context, Dispatcher& dispatcher, Robots& apps,
                                                        std::string name, std::string type, const std::string& node = {});  // node: 누구 것을 받을지 정한 노드 (Reception)
  ~TopicProbe() override;

  // 이 형식을 풀 코덱이 있나 (없으면 받을 수 없다)
  [[nodiscard]] bool decodable() const { return codec_ != nullptr; }
  // JSON 으로 바꿀 수 있나 (없으면 빈도 · 크기만)
  [[nodiscard]] bool has_json() const;
  // 구독이 실패한 사유 (같은 이름이 다른 형식으로 이미 있는 등). 없으면 ""
  [[nodiscard]] const std::string& error() const { return error_; }

  [[nodiscard]] std::optional<Sample> sample_from(const std::string& app) const;
  // 내용을 보일 로봇: 보는 로봇이 정해졌으면 그 로봇 (안 보냈으면 nullopt), 아니면 가장 최근에 보낸 로봇
  [[nodiscard]] std::optional<std::string> shown_app() const;
  [[nodiscard]] std::vector<std::string> robots() const override;
  void clear() override;

  // 구독을 끊는다 (화면 스레드에서. 여러 번 불러도 된다)
  void stop();

 private:
  struct Entry {
    Rate rate;
    std::size_t bytes = 0;
    std::string json;
    std::map<std::string, Clock::time_point> sampled;  // 낸 노드마다
    std::uint64_t sequence = 0;
  };

  TopicProbe(std::string name, std::string type, Dispatcher& dispatcher, Robots& apps, const srf_engine::net::TopicType* codec);
  // 구독 콜백 (엔진 스레드)
  void accept(const std::string& origin, const std::string& node, const void* message);

  const srf_engine::net::TopicType* codec_;
  std::string error_;
  std::map<std::string, Entry> by_app_;  // mutex_
  std::uint64_t sequence_ = 0;             // mutex_
  std::shared_ptr<srf_engine::detail::SubscriptionBase> subscription_;
};

}  // namespace srf_viz::core
