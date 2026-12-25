#pragma once
// 값이 바뀐 줄이 잠깐 밝아진다: 처음 보는 값은 아니고, 달라졌을 때부터 kGlow 동안. 늘 바뀌는 수 (Hz) 말고 상태 글에 쓴다.
#include <chrono>
#include <map>
#include <string>

namespace srf_viz::core {

class ChangeGlow {
 public:
  using Clock = std::chrono::steady_clock;
  static constexpr std::chrono::milliseconds kGlow{800};

  // key 줄의 지금 값을 알리고, 밝게 보일 때인지 받는다
  bool fresh(const std::string& key, const std::string& value, Clock::time_point now = Clock::now()) {
    const auto [found, first] = seen_.try_emplace(key, Seen{value, now - kGlow});
    if (!first && found->second.value != value) found->second = {value, now};
    return now - found->second.at < kGlow;
  }

 private:
  struct Seen {
    std::string value;
    Clock::time_point at;
  };
  std::map<std::string, Seen> seen_;
};

}  // namespace srf_viz::core
