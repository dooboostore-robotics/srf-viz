#include <cstdlib>

#include "support/check.hpp"

int main(int argc, char** argv) {
  ::setenv("LC_ALL", "C", 1);  // 이 PC 의 언어와 상관없이 영어 글로 본다 (--lang 을 읽는 시험이 언어를 고른다)
  return srf_viz::testing::run_all(argc > 1 ? argv[1] : "") == 0 ? 0 : 1;
}
