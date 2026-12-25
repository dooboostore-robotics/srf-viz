#include "srf_viz/tui/views/spinner.hpp"

namespace srf_viz::tui {

namespace {
std::string repeat(const char* glyph, int count) {
  std::string out;
  for (int i = 0; i < count; ++i) out += glyph;
  return out;
}
}  // namespace

std::string spinner(Busy busy, std::chrono::steady_clock::time_point now) {
  // 5 Hz 로만 바뀐다: ssh 로 한 번에 몇십 바이트
  const auto step = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() / 200;
  switch (busy) {
    case Busy::Connecting: {
      const int reach = static_cast<int>(step % 4);
      return "●" + repeat("╌", reach) + repeat(" ", 3 - reach) + "○";
    }
    case Busy::Searching: {
      const int around = static_cast<int>(step % 6), at = around < 4 ? around : 6 - around;  // 갔다가 돌아온다
      return repeat("·", at) + "▐▌" + repeat("·", 3 - at);
    }
    case Busy::Saving: {
      const int full = static_cast<int>(step % 6);
      return repeat("█", full) + repeat("▁", 5 - full);
    }
    case Busy::Waiting: {
      static constexpr const char* kTurn[] = {"◐", "◓", "◑", "◒"};
      return kTurn[step / 2 % 4] + repeat(" ", 4);
    }
  }
  return repeat(" ", kSpinnerWidth);
}

}  // namespace srf_viz::tui
