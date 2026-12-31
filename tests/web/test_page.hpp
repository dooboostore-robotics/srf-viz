#pragma once

#include <atomic>
#include <cstdio>
#include <string>

// 한 화면의 소켓 셋을 묶는 id: 부를 때마다 새것
inline std::string new_page() {
  static std::atomic<unsigned> count{0};
  char id[33];
  std::snprintf(id, sizeof(id), "%032x", ++count);
  return id;
}
inline std::string topic_path() { return "/ws/topic?page=" + new_page(); }

void web_page_tests();
