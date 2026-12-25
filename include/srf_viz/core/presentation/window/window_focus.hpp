#pragma once
// 화면 틀 안에서 키보드 포커스가 있는 곳: 왼쪽 칸 (토픽 · App) · 가운데 큰 보기 · 오른쪽 칸 (플러그인 메뉴) · 오른쪽 칸의 탭 줄 · 상단 상태바 (Tab 고리 순서).
namespace srf_viz::core {

enum class WindowFocus { Left, Main, Right, Tabs, States };

}  // namespace srf_viz::core
