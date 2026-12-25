[English](tui-expressions.md) · 한국어

# 터미널 뷰어의 표현 부품

글자로 그리는 부품들이다. 배치는 바꾸지 않고 (왼쪽 · 가운데 · 오른쪽), 그 안에 무엇을 어떻게 그리는지를 넓힌다. 지금 화면이 쓰는 것: 지도 (2D 지도 보기), 여러 줄 그래프 (토픽 · 앱 연결의 숫자 줄 아래, 낮은 창에서는 빠진다). 나머지는 보기 프로그램 (`tools/tui-gallery`) 에만 있다.

기법의 참고: [cli-kit](https://github.com/benjilx/cli-kit) (MIT). 코드 · 글자꼴 · 프레임은 가져오지 않고 새로 그렸다.

## 지키는 것

1. **그림마다 숫자나 글이 옆에 있다.** 색이나 모양만으로 말하지 않는다.
2. **움직임은 진짜 일이 있을 때만.** 끊긴 연결에 돌이를 그리지 않는다. 그래프는 새 값이 올 때만 나아간다 (시각을 안 본다).
3. **값이 그대로면 터미널로 0 바이트.** ssh 로 보는 화면이다.
4. **색이 없어도, ASCII 여도 읽힌다.** 고른 줄 · 포커스 · 상태는 글자나 뒤집힘으로도 보인다.
5. **터미널이 직접 그리는 글자만**: 상자 · 블록 · 점자, 그리고 이미 쓰던 ● ○ ◐ ✓ ✗ ❯ ▲. 글꼴에서 빌려 오는 글자 (◉ ◎ ◷) 는 칸보다 넓어 겹치고, octant 는 VTE 0.76 에 없다.
6. 색은 `core::Tone` 과 `core::palette` 에서만. 부품은 문장을 갖지 않는다 (글은 부르는 쪽이 준다).

## 부품

| 부품 | 파일 | 쓰는 곳 |
|---|---|---|
| 큰 숫자 (세 줄) | `tui/views/big_number` | 멀리서 보는 값 하나: Hz · 지연 · 배터리 |
| 흐르는 선 · 세로 막대 · 열 띠 | `tui/views/charts` — `trace` · `column_chart` · `heat_strip` | 1 분의 흐름. 끊기면 바닥의 납작한 빨간 선 |
| 둘레 | `charts` — `radar` | 스캔을 로봇 기준으로. 고리 = 1 m |
| 물통 | `charts` — `tank` | 끝을 아는 큰 일 (지도 받기 · 녹화 내보내기). 하는 동안만 물결 |
| 제목 있는 둥근 테두리 | `tui/views/panel` | 묶음. 포커스 = 강조색 + 뒤집힌 제목, `progress` = 테두리가 진행 막대 |
| 할 일 목록 | `core/presentation/task_step` · `task_list` | 여러 걸음짜리 일: 저장 → 면 만들기 → 끝 |
| 걸러지는 목록 | `core/presentation/filter_list` · `filter_list` | 토픽 · 지도 · App 고르기. 치면 걸러진다 |
| 노선도 | `core/presentation/route_map` · `route_map` | TF 나무 · App 연결. 깊은 줄기는 곧게 내려간다 |
| 돌이 | `tui/views/spinner` | 붙는 중 · 찾는 중 · 저장 중 · 답 기다림이 서로 다른 모양 |
| 바뀐 줄 | `core/presentation/change_glow` | 상태 글이 바뀌면 0.8 초 뒤집힌다 |
| 색 점 | `tui/painter/color_cell` — `ColorCanvas` | 카메라 · 깊이의 작은 그림 |
| 지도 | `tui/painter/dot_map_painter` | 아래 |

## 지도

글자 하나는 색이 둘뿐이다 (글자색 · 바탕색). 그래서 **반 블록이 1/4 블록보다 색을 더 내는 것은 아니다**: 위아래로 나누는 것은 1/4 블록의 일곱 가지 나누기 중 하나다. `DotMapPainter` 는 글자의 네 점을 따로 계산한 뒤 색이 가장 덜 틀리는 나누기를 고른다. 색이 둘 이하면 그대로 나오고, 셋 이상이면 가까운 색끼리 묶인다.

화면 단위는 점자 점 하나다 (글자의 가로 1/2 · 세로 1/4, 거의 정사각형). 옛 `TuiMapPainter` 는 단위가 1/4 블록 (1:2) 이라 지도가 세로로 두 배 늘어나 보였다. 이제 시험이 견주는 데만 쓴다.

한 칸을 다투는 규칙:

1. 글 (이름 · ● · ┼) > 점자 (스캔 · 길 · 화살표) > 지도 색. 뒤에 그린 겹침이 이긴다.
2. 점자가 놓인 칸은 바탕이 한 색이다. 벽이 조금이라도 있으면 벽 색, 없으면 네 점의 평균.
3. 점자가 없는 칸은 벽의 모양과 색이 먼저고, 나머지가 남은 한 색으로 섞인다.
4. 지도의 벽 칸은 하나도 안 빠진다. 점마다 가운데 하나가 아니라 덮는 곳을 모두 본다. 벽에는 costmap 을 칠하지 않는다.
5. 모르는 칸이 섞인 점은 섞인 만큼 어둡다. 빈 곳인 척하지 않는다.

색이 없는 터미널에서는 벽 = 꽉 찬 글자, 모름 = ░, 빈 곳 = 빈칸이고, 열 띠는 막대 높이로, 카메라는 진하기 (░▒▓█) 로 바뀐다.

## 보기

```bash
cmake -S . -B build -G Ninja -DSRF_VIZ_TUI_PROJECT_DIR=$PWD/tools/tui-gallery -DSRF_BUILD_VIZ=OFF -DSRF_BUILD_VIZ_WEB=OFF
ninja -C build srf_viz_tui_gallery
./build/tui/project/srf_viz_tui_gallery --server 127.0.0.1:9000                   # v = 부품 화면
./build/tui/project/srf_viz_tui_gallery --server 127.0.0.1:9000 --dump out        # 창 없이: out/*.ansi
python3 tools/tui-gallery/vte_shot.py out/parts.160x48.ansi parts.png 160x48      # gnome-terminal 과 같은 VTE 로 PNG (화면에 안 뜬다)
```

시험: `tests/tui/test_expressions.cpp` (벽 사라짐 0 · 막혀 보이는 문 0 (문이 지도의 글자 둘보다 넓을 때: 스캔 점이 앉은 문틀 글자는 통째로 벽이다) · 빈 곳으로 보이는 모름 0 · 폭 · 색 없음 · 가만한 화면 0 바이트), `tests/tui/test_screen_facts.cpp` (화면마다 보여야 하는 것의 표: 160×48 · 80×24 · 색 없음). 화면을 바꾸면 이 표에 새 것을 더하고, 있는 줄은 지우지 않는다.
