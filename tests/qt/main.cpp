#include <cstdlib>
#include <filesystem>

#include "support/check.hpp"

int main(int argc, char** argv) {
  ::setenv("LC_ALL", "C", 1);  // 영어 글로 본다
  const char* platform = std::getenv("QT_QPA_PLATFORM");
  if (platform == nullptr || *platform == '\0') ::setenv("QT_QPA_PLATFORM", "offscreen", 1);  // 사용자의 화면에 창을 띄우지 않게
  char own[] = "/tmp/srf_viz_qt_tests_XXXXXX";  // the settings of the user (~/.config/srf/viz.conf) stay as they are, and two runs at once do not share files
  if (::mkdtemp(own) == nullptr) return 1;
  ::setenv("XDG_CONFIG_HOME", own, 1), ::setenv("TMPDIR", own, 1);
  const int failed = srf_viz::testing::run_all(argc > 1 ? argv[1] : "");
  std::filesystem::remove_all(own);
  return failed == 0 ? 0 : 1;
}
