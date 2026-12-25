#pragma once
// 작업 결과: 값 또는 실패 사유 (Task 가 화면 스레드로 넘긴다). Unit = 값이 없는 결과.
#include <optional>
#include <string>
#include <utility>

#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

// 값이 없는 결과용
struct Unit {};

template <class T>
class Result {
 public:
  static Result success(T value) { return Result(std::move(value), {}); }
  static Result failure(std::string error) { return Result(std::nullopt, error.empty() ? std::string(tr("srf-viz.common.failed")) : std::move(error)); }

  [[nodiscard]] bool ok() const { return value_.has_value(); }
  explicit operator bool() const { return ok(); }
  [[nodiscard]] const T& value() const { return *value_; }
  [[nodiscard]] const T* operator->() const { return &*value_; }
  [[nodiscard]] const std::string& error() const { return error_; }

 private:
  Result(std::optional<T> value, std::string error) : value_(std::move(value)), error_(std::move(error)) {}
  std::optional<T> value_;
  std::string error_;
};

}  // namespace srf_viz::core
