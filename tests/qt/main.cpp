#include <cstdlib>

#include "support/check.hpp"

int main(int argc, char** argv) {
  ::setenv("LC_ALL", "C", 1);  // 영어 글로 본다
  const char* platform = std::getenv("QT_QPA_PLATFORM");
  if (platform == nullptr || *platform == '\0') ::setenv("QT_QPA_PLATFORM", "offscreen", 1);  // 사용자의 화면에 창을 띄우지 않게
  return srf_viz::testing::run_all(argc > 1 ? argv[1] : "") == 0 ? 0 : 1;
}
