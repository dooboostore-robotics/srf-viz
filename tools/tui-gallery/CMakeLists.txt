# 터미널 표현 부품 보기 (개발용): cmake -DSRF_VIZ_TUI_PROJECT_DIR=<srf-viz>/tools/tui-gallery
find_package(JPEG REQUIRED)  # 색 카메라는 JPEG 로 온다
add_executable(srf_viz_tui_gallery main.cpp gallery_view.cpp map_score.cpp ../../src/tui/painter/tui_map_painter.cpp)
target_include_directories(srf_viz_tui_gallery PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(srf_viz_tui_gallery PRIVATE srf_viz::features_tui JPEG::JPEG)
target_compile_options(srf_viz_tui_gallery PRIVATE -Wall -Wextra -Wpedantic)
