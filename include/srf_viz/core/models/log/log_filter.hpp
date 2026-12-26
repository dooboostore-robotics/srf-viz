#pragma once
// 로그 거르기 (Specification): 최소 수준 (d 전부 · i INFO 이상 · w WARN 이상 · e ERROR 이상) + 로봇. 키 · 이름표는 세 화면 공통.
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "srf_viz/core/models/log/log_entry.hpp"

namespace srf_viz::core {

class LogFilter {
 public:
  // 파이썬 logging 과 같은 숫자 (msgs::Log::level)
  enum class Level : int { All = 0, Info = 20, Warn = 30, Error = 40 };
  struct Choice {
    const char* key;
    Level level;
    const char* label;
  };
  static constexpr int kWarn = 30;
  static constexpr int kError = 40;

  // d · i · w · e 순서
  [[nodiscard]] static std::span<const Choice> choices();
  [[nodiscard]] static std::optional<Level> from_key(std::string_view key);
  [[nodiscard]] static std::string_view label(Level level);

  [[nodiscard]] Level level() const { return level_; }
  void set_level(Level level) { level_ = level; }
  // app: 이 App 이 보낸 줄만 ("" = 모든 App)
  [[nodiscard]] bool accepts(const LogEntry& entry, const std::string& app) const;

 private:
  Level level_ = Level::All;
};

}  // namespace srf_viz::core
