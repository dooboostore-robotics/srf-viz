#pragma once
// 여러 걸음짜리 일의 한 걸음 (저장 → 면 만들기 → 끝, 붙기 → 토픽 → 첫 지도 …). 화면은 이것을 할 일 목록으로 그린다.
#include <string>

namespace srf_viz::core {

enum class TaskState { Todo, Running, Done, Failed };

struct TaskStep {
  std::string name;
  TaskState state = TaskState::Todo;
  double seconds = 0.0;  // 걸린 시간 (Todo 면 안 보인다)
  std::string note{};    // 실패 까닭 · 크기 …
};

}  // namespace srf_viz::core
