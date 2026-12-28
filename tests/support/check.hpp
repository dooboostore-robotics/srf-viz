#pragma once
// 아주 작은 시험 틀: CHECK 는 Release 에서도 돈다 (assert 와 달리). 실패하면 이름과 줄을 찍고 세어 둔다.
//   TEST(store_shares_slot) { CHECK(&a == &b); }   main 은 tests/core/main.cpp 처럼 run_all() 을 부른다
#include <time.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

namespace srf_viz::testing {

struct Case {
  const char* name;
  std::function<void()> body;
};

inline std::vector<Case>& cases() {
  static std::vector<Case> all;
  return all;
}
inline int& failures() {
  static int count = 0;
  return count;
}

struct Register {
  Register(const char* name, std::function<void()> body) { cases().push_back({name, std::move(body)}); }
};

inline void fail(const char* expr, const char* file, int line) {
  std::printf("  FAIL %s:%d: %s\n", file, line, expr);
  ++failures();
}

// 이름에 filter 가 들어간 것만 (비면 모두). 실패 수를 돌려준다
inline int run_all(const std::string& filter = {}) {
  int ran = 0;
  for (const auto& c : cases()) {
    if (!filter.empty() && std::string(c.name).find(filter) == std::string::npos) continue;
    const int before = failures();
    c.body();
    ++ran;
    std::printf("%s %s\n", failures() == before ? "ok  " : "FAIL", c.name);
  }
  std::printf("%d cases, %d failures\n", ran, failures());
  return failures();
}

// 화면 글 "clock +1.21 s (±10 ms)" 의 값 (없으면 0). 바쁘면 표본이 늦어 몇십 ms 어긋나게 재니, 글이 아니라 값의 범위로 본다
inline double shown_clock(const std::string& text) {
  const std::string mark = "clock +";
  const auto at = text.find(mark);
  return at == std::string::npos ? 0.0 : std::strtod(text.c_str() + at + mark.size(), nullptr);
}

// 이 스레드가 기다린 시간 (ms): 지난 시간에서 일한 시간을 뺀다. 답을 기다려 멎은 것만 센다 — 그리기가 느린 것은 아니다
class Waited {
 public:
  [[nodiscard]] double ms() const { return std::max(0.0, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin_).count() - (busy_ms() - busy_)); }

 private:
  static double busy_ms() {
    timespec now{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &now);
    return static_cast<double>(now.tv_sec) * 1e3 + static_cast<double>(now.tv_nsec) / 1e6;
  }
  std::chrono::steady_clock::time_point begin_ = std::chrono::steady_clock::now();
  double busy_ = busy_ms();
};

}  // namespace srf_viz::testing

#define SRF_TEST_CAT2(a, b) a##b
#define SRF_TEST_CAT(a, b) SRF_TEST_CAT2(a, b)
#define TEST(name)                                                                                   \
  static void SRF_TEST_CAT(test_, name)();                                                           \
  static const ::srf_viz::testing::Register SRF_TEST_CAT(register_, name)(#name, SRF_TEST_CAT(test_, name)); \
  static void SRF_TEST_CAT(test_, name)()
#define CHECK(expr) ((expr) ? (void)0 : ::srf_viz::testing::fail(#expr, __FILE__, __LINE__))
