cmake_minimum_required(VERSION 3.25)
project(srf_viz VERSION 0.0.1 LANGUAGES CXX)

if(PROJECT_IS_TOP_LEVEL)
  set(CMAKE_CXX_STANDARD 20)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  set(CMAKE_CXX_EXTENSIONS OFF)
  set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
  include(CTest)
endif()

# srf engine: from the parent project, or a srf-engine checkout (default: next to srf-viz).
if(NOT TARGET srf_engine::srf_engine)
  set(SRF_ENGINE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../srf-engine" CACHE PATH "srf-engine checkout (fetched from GitHub when missing)")
  set(SRF_ENGINE_GIT_TAG "main" CACHE STRING "srf-engine branch or tag to fetch when there is no checkout")
  set(_srf_viz_tests ${SRF_BUILD_TESTS})
  set(SRF_BUILD_TESTS OFF)  # the engine's own tests belong to srf-engine
  set(SRF_BUILD_BENCH OFF)
  if(EXISTS "${SRF_ENGINE_DIR}/CMakeLists.txt")
    add_subdirectory(${SRF_ENGINE_DIR} srf_engine)
  else()  # not next to this repo: fetch it once on the first configure
    include(FetchContent)
    FetchContent_Declare(srf_engine GIT_REPOSITORY https://github.com/dooboostore-robotics/srf-engine.git GIT_TAG ${SRF_ENGINE_GIT_TAG} GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(srf_engine)
  endif()
  set(SRF_BUILD_TESTS ${_srf_viz_tests})
endif()

# srf_tf::srf_tf (TF buffer, listener, broadcasters): from the parent project, or a srf-tf checkout next to this repo.
if(NOT TARGET srf_tf::srf_tf)
  set(SRF_TF_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../srf-tf" CACHE PATH "srf-tf checkout (fetched from GitHub when missing)")
  if(EXISTS "${SRF_TF_DIR}/CMakeLists.txt")
    add_subdirectory(${SRF_TF_DIR} srf_tf_build)
  else()
    include(FetchContent)
    FetchContent_Declare(srf_tf GIT_REPOSITORY https://github.com/dooboostore-robotics/srf-tf.git GIT_TAG main GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(srf_tf)
  endif()
endif()

option(SRF_BUILD_TESTS "Build srf-viz tests" ${PROJECT_IS_TOP_LEVEL})

option(SRF_BUILD_VIZ "Build the Qt viewer (needs Qt6)" ON)
option(SRF_BUILD_VIZ_WEB "Build the web viewer gateway" ON)
option(SRF_BUILD_VIZ_TUI "Build the terminal viewer (FTXUI)" ON)

set(SRF_VIZ_INCLUDE $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include> $<INSTALL_INTERFACE:include>)

# ---------------------------------------------------------------------------
# core (srf_viz::core): 프레임워크를 모르는 공용층 — Store · services (토픽 · 서비스 · 액션) · Robots · Frames · Task · 지도 계산 (docs/architecture.md)
add_library(srf_viz_core STATIC
  src/core/point_boxes.cpp
  src/core/block_mesh.cpp
  src/core/splats.cpp
  src/core/hole_fill.cpp
  src/core/fill_choice.cpp
  src/core/worker.cpp
  src/core/reception.cpp
  src/core/robots.cpp
  src/core/store.cpp
  src/core/services/cancel_lane.cpp
  src/core/services/goal_watch.cpp
  src/core/services/goal_gate.cpp
  src/core/services/goal.cpp
  src/core/services/action_service.cpp
  src/core/drive_channel.cpp
  src/core/frames.cpp
  src/core/static_transforms.cpp
  src/core/time_chart.cpp
  src/core/map/grid_frame.cpp
  src/core/map/map_grid.cpp
  src/core/map/cost_grid.cpp
  src/core/map/center_snap.cpp
  src/core/map/layers/grid_layer.cpp
  src/core/map/layers/costmap_layer.cpp
  src/core/map/layers/path_layer.cpp
  src/core/map/layers/scan_layer.cpp
  src/core/map/layers/frame_layer.cpp
  src/core/map/layers/pose_list_layer.cpp
  src/core/map/layers/polygon_layer.cpp
  src/core/map/tools/tool_support.cpp
  src/core/map/tools/pose_tool.cpp
  src/core/map/tools/waypoint_tool.cpp
  src/core/map/tools/point_tool.cpp
  src/core/map/tools/polygon_tool.cpp
  src/core/map/tools/brush_tool.cpp
  src/core/map/map_scene.cpp
  src/core/presentation/dialogs/line_editing.cpp
  src/core/presentation/dialogs/confirm_dialog_model.cpp
  src/core/presentation/dialogs/input_dialog_model.cpp
  src/core/presentation/dialogs/select_dialog_model.cpp
  src/core/presentation/dialogs/multi_select_dialog_model.cpp
  src/core/presentation/dialogs/targets_dialog_model.cpp
  src/core/presentation/dialogs/pager_dialog_model.cpp
  src/core/presentation/dialogs/form_dialog_model.cpp
  src/core/presentation/figure.cpp
  src/core/presentation/filter_list.cpp
  src/core/presentation/route_map.cpp
  src/core/presentation/menus/menu_cursor.cpp
  src/core/presentation/pages/main_menu_model.cpp
  src/core/presentation/window/key_help.cpp
  src/core/presentation/window/pane_layout.cpp
  src/core/presentation/menus/section_cursor.cpp
  src/core/models/map/map_layer_set.cpp
  src/core/models/topics/pretty_json.cpp
  src/core/models/topics/app_topics.cpp
  src/core/models/topics/topic_catalog.cpp
  src/core/models/topics/topic_detail.cpp
  src/core/models/topics/topic_choice.cpp
  src/core/models/topics/topic_probe.cpp
  src/core/models/topics/topics_model.cpp
  src/core/models/log/log_buffer.cpp
  src/core/models/log/log_filter.cpp
  src/core/models/log/log_model.cpp
  src/core/models/diagnostics/raw_diagnostics.cpp
  src/core/models/diagnostics/aggregated_diagnostics.cpp
  src/core/models/diagnostics/app_diagnostics.cpp
  src/core/models/diagnostics/diagnostics_model.cpp
  src/core/models/apps/app_card.cpp
  src/core/models/apps/app_servers.cpp
  src/core/models/apps/connect_to_me.cpp
  src/core/models/apps/link_history.cpp
  src/core/models/apps/app_detail.cpp
  src/core/models/apps/apps_format.cpp
  src/core/models/apps/apps_model.cpp
  src/core/models/e_stop/e_stop_model.cpp)
add_library(srf_viz::core ALIAS srf_viz_core)
srf_engine_translations(srf_viz_core)  # artifacts/lang: Qt · TUI · 웹이 같이 쓴다
target_include_directories(srf_viz_core PUBLIC ${SRF_VIZ_INCLUDE})
find_package(Threads REQUIRED)
target_link_libraries(srf_viz_core PUBLIC srf_engine::srf_engine srf_tf::srf_tf Threads::Threads)
target_compile_options(srf_viz_core PRIVATE -Wall -Wextra -Wpedantic)
set_source_files_properties(src/core/hole_fill.cpp PROPERTIES COMPILE_OPTIONS -ffp-contract=off)  # ARM 의 FMA 는 끝자리를 바꾼다: 웹과 같은 삼각형이 되게
install(TARGETS srf_viz_core ARCHIVE DESTINATION lib)
if(SRF_BUILD_TESTS)
  add_executable(srf_viz_core_tests tests/core/test_core.cpp tests/core/test_actions.cpp tests/core/test_map.cpp tests/core/test_point_boxes.cpp tests/core/test_block_mesh.cpp tests/core/test_splats.cpp tests/core/test_hole_fill.cpp tests/core/test_fill_choice.cpp tests/core/test_presentation.cpp tests/core/test_time_chart.cpp tests/core/test_topics.cpp tests/core/test_log.cpp tests/core/test_diagnostics.cpp tests/core/test_apps.cpp tests/core/test_e_stop.cpp tests/core/main.cpp)
  target_include_directories(srf_viz_core_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
  target_link_libraries(srf_viz_core_tests PRIVATE srf_viz::core)
  add_test(NAME srf_viz_core_tests COMMAND srf_viz_core_tests)
  add_test(NAME srf_viz_translations COMMAND python3 ${srf_engine_SOURCE_DIR}/tools/check_translations.py ${CMAKE_CURRENT_SOURCE_DIR})
  find_program(NODE_EXECUTABLE node)  # 웹의 상자 셈 (src/web/front/src/draw/point_boxes.ts) 도 같은 답인지. TypeScript 를 바로 읽는 node (22.18 부터) 가 없으면 건너뛴다
  if(NODE_EXECUTABLE)
    execute_process(COMMAND ${NODE_EXECUTABLE} -p process.features.typescript OUTPUT_VARIABLE node_reads_ts OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  endif()
  if(node_reads_ts STREQUAL "strip" OR node_reads_ts STREQUAL "transform")
    add_test(NAME srf_viz_points3d_js COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_points3d.mjs)
    add_test(NAME srf_viz_shapes_js COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_shapes.mjs)
    add_test(NAME srf_viz_point_boxes_js COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_point_boxes.mjs)
    add_test(NAME srf_viz_fill_choice_js COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_fill_choice.mjs)
    add_test(NAME srf_viz_time_chart_js COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_time_chart.mjs)
    add_test(NAME srf_viz_hole_fill_js COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_hole_fill.mjs)
    add_test(NAME srf_viz_splats3d_js COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_splats3d.mjs)
    add_test(NAME srf_viz_mesh3d_js COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mesh3d.mjs)
    add_test(NAME srf_viz_tip_handle_js COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_tip_handle.mjs)
    add_test(NAME srf_viz_cameras_js COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/web/test_cameras.mjs)
    add_test(NAME srf_viz_urdf_mesh_js COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_urdf_mesh.mjs)
  endif()
endif()


# ---------------------------------------------------------------------------
# Qt viewer (srf_viz::qt + built-in panels srf_viz::qt_plugins + srf_viz_app)
if(SRF_BUILD_VIZ)
  find_package(Qt6 6.4 QUIET COMPONENTS Core Gui Widgets)
  if(NOT Qt6_FOUND)
    message(STATUS "srf-viz: Qt6 not found — skipping the Qt viewer (install qt6-base-dev)")
  else()
    # Homebrew Qt 6.9's macOS config still links the removed AGL.framework; Qt itself does not use it.
    if(APPLE AND TARGET WrapOpenGL::WrapOpenGL)
      get_target_property(_srf_wrap_opengl_libs WrapOpenGL::WrapOpenGL INTERFACE_LINK_LIBRARIES)
      if(_srf_wrap_opengl_libs)
        list(FILTER _srf_wrap_opengl_libs EXCLUDE REGEX "AGL")
        set_target_properties(WrapOpenGL::WrapOpenGL PROPERTIES INTERFACE_LINK_LIBRARIES "${_srf_wrap_opengl_libs}")
      endif()
    endif()

    add_library(srf_viz_qt STATIC
      src/qt/qt_dispatcher.cpp
      src/qt/app_frames.cpp
      src/qt/merged_diagnostics.cpp
      src/qt/viz_model.cpp
      src/qt/viz_window.cpp
      src/qt/window/command_watch.cpp
      src/qt/window/command_watch.hpp
      src/qt/window/control_panel.cpp
      src/qt/window/control_panel.hpp
      src/qt/window/follow_switch.cpp
      src/qt/window/follow_switch.hpp
      src/qt/window/offline_note.cpp
      src/qt/window/offline_note.hpp
      src/qt/window/panel_route.cpp
      src/qt/window/panel_route.hpp
      src/qt/window/scene_views.cpp
      src/qt/window/scene_views.hpp
      src/qt/window/side_panes.cpp
      src/qt/window/side_panes.hpp
      src/qt/window/target_memory.cpp
      src/qt/window/view_foot.cpp
      src/qt/window/view_foot.hpp
      src/qt/window/view_tabs.cpp
      src/qt/window/view_tabs.hpp
      src/qt/viz.cpp
      src/qt/viz_cli.cpp
      src/qt/drawing/grid_image.cpp
      src/qt/drawing/tool.hpp
      src/qt/map/layers/axes_layer.cpp
      src/qt/map/layers/costmap_layer.cpp
      src/qt/map/layers/goal_layer.cpp
      src/qt/map/layers/grid_layer.cpp
      src/qt/map/layers/grid_picture.cpp
      src/qt/map/layers/map_layer.cpp
      src/qt/map/layers/odometry_layer.cpp
      src/qt/map/layers/overlay_layer.cpp
      src/qt/map/layers/path_layer.cpp
      src/qt/map/layers/robot_layer.cpp
      src/qt/map/layers/scan_layer.cpp
      src/qt/map/layers/trail_layer.cpp
      src/qt/map/layers/waypoints_layer.cpp
      src/qt/map/map_brush.cpp
      src/qt/map/map_camera.cpp
      src/qt/map/map_frames.cpp
      src/qt/map/map_view.cpp
      src/qt/map/tool.hpp
      src/qt/map/tools/camera_tool.cpp
      src/qt/map/tools/pick_point.cpp
      src/qt/map/tools/pose_tool.cpp
      src/qt/scene/layers/arm_preview_layer.cpp
      src/qt/scene/layers/axes_layer.cpp
      src/qt/scene/layers/costmap_image.cpp
      src/qt/scene/layers/costmap_layer.cpp
      src/qt/scene/layers/costmap_voxels.cpp
      src/qt/scene/layers/ghost_layer.cpp
      src/qt/scene/layers/goal_layer.cpp
      src/qt/scene/layers/grid_layer.cpp
      src/qt/scene/layers/hud_layer.cpp
      src/qt/scene/layers/imu_layer.cpp
      src/qt/scene/layers/joint_axes_layer.cpp
      src/qt/scene/layers/logs_layer.cpp
      src/qt/scene/layers/map_layer.cpp
      src/qt/scene/layers/odometry_layer.cpp
      src/qt/scene/layers/overlay_layer.cpp
      src/qt/scene/layers/path_layer.cpp
      src/qt/scene/layers/robot_layer.cpp
      src/qt/scene/layers/scan_layer.cpp
      src/qt/scene/layers/trail_layer.cpp
      src/qt/scene/layers/underlay_layer.cpp
      src/qt/scene/layers/waypoints_layer.cpp
      src/qt/scene/scene_brush.cpp
      src/qt/scene/scene_camera.cpp
      src/qt/scene/scene_frames.cpp
      src/qt/scene/scene_view.cpp
      src/qt/scene/tools/arm_target.cpp
      src/qt/scene/tools/camera_tool.cpp
      src/qt/scene/tools/goal_tool.cpp
      src/qt/scene/tools/pick_point.cpp
      src/qt/scene/tools/pose_tool.cpp
      src/qt/scene/scene_tool.hpp
      src/qt/tip_handle.cpp
      src/qt/point_cloud_layer.cpp
      src/qt/point_style.cpp
      src/qt/scene_canvas.cpp
      src/qt/key_bindings.cpp
      src/qt/costmap_color.cpp
      src/qt/viz_plugin.cpp
      src/qt/topic_echo.cpp
      src/qt/app_overlays.cpp
      src/qt/display_tools.cpp
      src/qt/theme.cpp
      src/qt/app_readout.cpp
      src/qt/picture.cpp
      src/qt/point_size.cpp
      src/qt/tool_line.cpp
      src/qt/app_layers_table.cpp
      src/qt/status_dot.cpp
      src/qt/panel_box.cpp
      src/qt/target_button.cpp
      src/qt/target_button.hpp
      src/qt/target_menu/target_menu.cpp
      src/qt/target_menu/target_menu.hpp
      src/qt/target_menu/stop_button.cpp
      src/qt/target_menu/stop_button.hpp
      src/qt/target_menu/app_servers_box.cpp
      src/qt/target_menu/app_servers_box.hpp
      src/qt/target_menu/server_line.cpp
      src/qt/target_menu/server_line.hpp
      src/qt/target_menu/server_form.cpp
      src/qt/target_menu/server_form.hpp
      src/qt/flow_layout.cpp
      src/qt/flow_layout.hpp
      src/qt/viz_header.cpp
      src/qt/viz_header.hpp
      src/qt/toast.cpp
      src/qt/toast.hpp
      src/qt/app_topics/topic_counter.cpp
      src/qt/app_topics/topic_table.cpp
      src/qt/app_topics/topic_line.cpp
      src/qt/app_topics/topic_line.hpp
      src/qt/app_topics/app_topics_box.cpp
      src/qt/app_topics/app_topics_box.hpp
      src/qt/app_topics/app_topics_panel.cpp
      src/qt/app_topics/app_topics_panel.hpp
      include/srf_viz/qt/theme.hpp
      include/srf_viz/qt/status_dot.hpp
      include/srf_viz/qt/panel_box.hpp
      src/qt/app_scope.cpp
      src/qt/robot_model.cpp
      src/qt/robot_mesh.cpp
      src/qt/part_painter.cpp
      src/qt/collada_reader.cpp
      src/qt/time_chart.cpp
      src/qt/attitude_view.cpp
      src/qt/topic_dialog.cpp
      src/qt/topic_picker.cpp
      src/qt/fill_box.cpp
      src/qt/translator.cpp
      include/srf_viz/qt/topic_echo.hpp
      include/srf_viz/qt/app_overlays.hpp
      include/srf_viz/qt/robot_model.hpp
      include/srf_viz/qt/robot_mesh.hpp
      include/srf_viz/qt/topic_dialog.hpp
      include/srf_viz/qt/topic_picker.hpp
      include/srf_viz/qt/fill_box.hpp
      include/srf_viz/qt/translator.hpp
      include/srf_viz/qt/viz_model.hpp
      include/srf_viz/qt/viz_window.hpp
      include/srf_viz/qt/viz.hpp
      include/srf_viz/qt/viz_cli.hpp
      include/srf_viz/qt/map_view.hpp
      include/srf_viz/qt/scene_view.hpp
      include/srf_viz/qt/scene/arm_preview.hpp
      include/srf_viz/qt/scene/ghost.hpp
      include/srf_viz/qt/scene/goal_marker.hpp
      include/srf_viz/qt/tip_handle.hpp
      include/srf_viz/qt/point_cloud_layer.hpp
      include/srf_viz/qt/point_style.hpp
      include/srf_viz/qt/key_bindings.hpp
      include/srf_viz/qt/costmap_color.hpp
      include/srf_viz/qt/viz_plugin.hpp)
    add_library(srf_viz::qt ALIAS srf_viz_qt)
    set_target_properties(srf_viz_qt PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON)
    target_include_directories(srf_viz_qt PUBLIC ${SRF_VIZ_INCLUDE} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/qt)
    target_link_libraries(srf_viz_qt PUBLIC srf_viz::core srf_engine::srf_engine srf_tf::srf_tf Qt6::Core Qt6::Gui Qt6::Widgets)
    target_compile_options(srf_viz_qt PRIVATE -Wall -Wextra -Wpedantic)


    # Built-in panels, split out of VizWindow as plugins.
    add_library(srf_viz_qt_plugins STATIC
      src/qt/plugins/registry.cpp
      src/qt/plugins/apps/apps_view.cpp
      src/qt/plugins/apps/apps_view.hpp
      src/qt/plugins/apps/apps_qt_plugin.cpp
      src/qt/plugins/apps/apps_qt_plugin.hpp
      src/qt/plugins/diagnostics/diagnostics_view.cpp
      src/qt/plugins/diagnostics/diagnostics_view.hpp
      src/qt/plugins/diagnostics/diagnostics_qt_plugin.cpp
      src/qt/plugins/diagnostics/diagnostics_qt_plugin.hpp
      include/srf_viz/qt/plugins/registry.hpp)
    add_library(srf_viz::qt_plugins ALIAS srf_viz_qt_plugins)
    set_target_properties(srf_viz_qt_plugins PROPERTIES AUTOMOC ON)
    target_include_directories(srf_viz_qt_plugins PUBLIC ${SRF_VIZ_INCLUDE})
    target_link_libraries(srf_viz_qt_plugins PUBLIC srf_viz::qt)
    target_compile_options(srf_viz_qt_plugins PRIVATE -Wall -Wextra -Wpedantic)

    # Stand-alone viewer: an empty grid with the built-in panels, to try the viewer itself.
    if(SRF_BUILD_TESTS)
      add_executable(srf_viz_qt_tests tests/qt/test_map.cpp tests/qt/test_qt.cpp tests/qt/test_scene.cpp tests/qt/test_targets.cpp tests/qt/test_tip_handle.cpp tests/qt/main.cpp)
      target_include_directories(srf_viz_qt_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/src/qt)
      target_link_libraries(srf_viz_qt_tests PRIVATE srf_viz::qt srf_viz::qt_plugins)
      target_compile_options(srf_viz_qt_tests PRIVATE -Wall -Wextra -Wpedantic)
      add_test(NAME srf_viz_qt_tests COMMAND srf_viz_qt_tests)
    endif()

    add_executable(srf_viz_app src/qt/main.cpp)
    set_target_properties(srf_viz_app PROPERTIES OUTPUT_NAME srf_viz_qt AUTOMOC ON RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qt")
    target_link_libraries(srf_viz_app PRIVATE srf_viz::qt srf_viz::qt_plugins)

    # Project viewer plugins / app (e.g. default-ws/viz/qt): the project brings its own main.
    set(SRF_VIZ_PROJECT_DIR "" CACHE PATH "Optional project-specific Qt viewer plugin/app directory")
    if(SRF_VIZ_PROJECT_DIR)
      add_subdirectory(${SRF_VIZ_PROJECT_DIR} ${CMAKE_CURRENT_BINARY_DIR}/qt/project)
    endif()
    install(TARGETS srf_viz_qt srf_viz_qt_plugins ARCHIVE DESTINATION lib)
  endif()
endif()

# ---------------------------------------------------------------------------
# Web viewer gateway (srf_viz::web + srf_viz_web) — serves artifacts/web and relays topics over WebSocket.
if(SRF_BUILD_VIZ_WEB)
  find_package(Threads REQUIRED)
  add_library(srf_viz_web_core STATIC
    src/web/viz_web.cpp
    src/web/viz_web_cli.cpp
    src/web/viz_web_plugins.cpp
    src/web/plugins/apps/apps_web_plugin.cpp
    src/web/plugins/diagnostics/diagnostics_web_plugin.cpp
    src/web/context_link.cpp
    src/web/http_server.cpp
    src/web/channel/topic_channel.cpp
    src/web/channel/topic_rules.cpp
    src/web/channel/call_channel.cpp
    src/web/channel/web_page.cpp
    src/web/channel/web_pages.cpp
    src/web/channel/web_socket_session.cpp
    src/web/web_auth.cpp
    src/web/web_rpc.cpp
    src/web/websocket.cpp
    src/web/pin_notice.cpp
    src/web/connection/connection.cpp
    src/web/connection/plain_connection.cpp
    src/web/connection/socket.cpp)
  add_library(srf_viz::web ALIAS srf_viz_web_core)
  target_include_directories(srf_viz_web_core PUBLIC ${SRF_VIZ_INCLUDE})
  target_link_libraries(srf_viz_web_core PUBLIC Threads::Threads srf_engine::srf_engine srf_viz::core)
  target_compile_definitions(srf_viz_web_core PUBLIC SRF_VIZ_WEB_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/artifacts/web")
  target_include_directories(srf_viz_web_core PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
  target_compile_options(srf_viz_web_core PRIVATE -Wall -Wextra -Wpedantic)
  # HTTPS (--https). Without OpenSSL 3 (a cross build without its arm64 files) the viewer is made all the same, with HTTP only
  find_package(OpenSSL 3 QUIET COMPONENTS SSL)
  if(OpenSSL_FOUND)
    target_sources(srf_viz_web_core PRIVATE
      src/web/tls/certificate.cpp
      src/web/tls/certificate_folder.cpp
      src/web/tls/socket_bio.cpp
      src/web/tls/tls_connection.cpp
      src/web/tls/tls_context.cpp)
    target_link_libraries(srf_viz_web_core PRIVATE OpenSSL::SSL)
  else()
    target_sources(srf_viz_web_core PRIVATE src/web/tls/without_openssl.cpp)
    message(STATUS "srf_viz: no OpenSSL 3 (libssl-dev), the web viewer has HTTP only")
  endif()

  # The page: made again when its sources changed. Without Node, pnpm or the packages checkout (a robot) the committed artifacts/web is served as it is
  find_program(NODE_EXECUTABLE node)
  find_program(PNPM_EXECUTABLE pnpm)
  set(web "${CMAKE_CURRENT_SOURCE_DIR}/src/web/front")
  if(NODE_EXECUTABLE AND PNPM_EXECUTABLE AND EXISTS "${web}/../../../../dooboostore-develop/packages/@dooboostore/simple-web-component/src/index.ts")
    get_filename_component(node_dir "${NODE_EXECUTABLE}" DIRECTORY)
    get_filename_component(pnpm_dir "${PNPM_EXECUTABLE}" DIRECTORY)
    set(SRF_VIZ_WEB_BUILD "${CMAKE_COMMAND}" -E env "PATH=${node_dir}:${pnpm_dir}:$ENV{PATH}" "${web}/build.sh" CACHE INTERNAL "")
    add_custom_target(srf_viz_web_page  # looked at in every build: test_built.py compares contents, so a pull or a change in the same second is seen too
      COMMAND python3 "${CMAKE_CURRENT_SOURCE_DIR}/tests/web/test_built.py" -q BuiltTest.test_built_from_these_sources 2> "${CMAKE_CURRENT_BINARY_DIR}/web_page.log"
              || ${SRF_VIZ_WEB_BUILD} --prefer-offline
      COMMENT "Web viewer page (artifacts/web)" VERBATIM)
    add_dependencies(srf_viz_web_core srf_viz_web_page)
  else()
    message(STATUS "srf_viz: no Node, pnpm or packages checkout, the web viewer serves the committed artifacts/web")
  endif()

  # srf_viz_web_library(<target>): the panels of a library, <library>/viz/web/front/*.ts → <library>/artifacts/viz/web/<library>.js. Made again and tested like the page. Called in <library>/viz; an app gives its folder: srf_viz_web_library(<target> <folder>)
  function(srf_viz_web_library target)
    if(ARGC GREATER 1)
      set(library "${ARGV1}")
    else()
      cmake_path(GET CMAKE_CURRENT_SOURCE_DIR PARENT_PATH library)
    endif()
    set(built python3 "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/tests/web/test_built.py" --library "${library}")
    if(TARGET srf_viz_web_page)
      add_custom_target(${target}_page
        COMMAND ${built} -q LibraryTest.test_built_from_these_sources 2> "${CMAKE_CURRENT_BINARY_DIR}/web_page.log" || ${SRF_VIZ_WEB_BUILD} --library "${library}" --prefer-offline
        COMMENT "Web panels of ${library}" VERBATIM)
      add_dependencies(${target} ${target}_page)
    endif()
    if(SRF_BUILD_TESTS)
      add_test(NAME ${target}_built COMMAND ${built})
    endif()
  endfunction()

  # Core web viewer: the gateway with the built-in panels only.
  add_executable(srf_viz_web src/web/main.cpp)
  target_link_libraries(srf_viz_web PRIVATE srf_viz::web)
  target_compile_options(srf_viz_web PRIVATE -Wall -Wextra -Wpedantic)
  set_target_properties(srf_viz_web PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/web")

  if(SRF_BUILD_TESTS)
    add_executable(srf_viz_web_tests tests/test_web.cpp tests/web/test_page.cpp tests/web/test_stops.cpp tests/web/test_actions.cpp)
    target_include_directories(srf_viz_web_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    target_link_libraries(srf_viz_web_tests PRIVATE srf_viz::web)
    add_test(NAME srf_viz_web_tests COMMAND srf_viz_web_tests)
    if(OpenSSL_FOUND)  # the same tests again over TLS, and those of TLS itself
      target_sources(srf_viz_web_tests PRIVATE tests/web/test_tls.cpp)
      target_compile_definitions(srf_viz_web_tests PRIVATE SRF_VIZ_WEB_TEST_TLS)
      target_link_libraries(srf_viz_web_tests PRIVATE OpenSSL::SSL)
    endif()
    add_test(NAME srf_viz_web_built COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/web/test_built.py)
    if(NODE_EXECUTABLE)  # 진짜 Chrome 으로: 없으면 건너뛴다 (globals 는 esbuild 로)
      add_test(NAME srf_viz_web_globals COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/web/test_globals.mjs)
      add_test(NAME srf_viz_web_host COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/web/test_host.mjs $<TARGET_FILE:srf_viz_web>)
      add_test(NAME srf_viz_web_parts COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/web/test_parts.mjs $<TARGET_FILE:srf_viz_web>)
      add_test(NAME srf_viz_web_language COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/web/test_language.mjs $<TARGET_FILE:srf_viz_web>)
      add_test(NAME srf_viz_web_connection COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/web/test_connection.mjs $<TARGET_FILE:srf_viz_web>)
      add_test(NAME srf_viz_web_e_stop COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/web/test_e_stop.mjs $<TARGET_FILE:srf_viz_web>)
      add_test(NAME srf_viz_web_targets COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/web/test_targets.mjs $<TARGET_FILE:srf_viz_web>)
      add_test(NAME srf_viz_web_app_state COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/web/test_app_state.mjs $<TARGET_FILE:srf_viz_web>)
      add_test(NAME srf_viz_web_publish COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/web/test_publish.mjs $<TARGET_FILE:srf_viz_web>)
      add_test(NAME srf_viz_web_https COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/web/test_https.mjs $<TARGET_FILE:srf_viz_web>)
      set_tests_properties(srf_viz_web_e_stop srf_viz_web_globals srf_viz_web_host srf_viz_web_parts srf_viz_web_language srf_viz_web_connection srf_viz_web_targets srf_viz_web_app_state srf_viz_web_publish srf_viz_web_https PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
    endif()
  endif()

  # Project web viewer app (e.g. recycling-ws/viz/web): the project brings its own main and JS.
  set(SRF_VIZ_WEB_PROJECT_DIR "" CACHE PATH "Optional project-specific web viewer plugin/app directory")
  if(SRF_VIZ_WEB_PROJECT_DIR)
    add_subdirectory(${SRF_VIZ_WEB_PROJECT_DIR} ${CMAKE_CURRENT_BINARY_DIR}/web/project)
  endif()
  install(TARGETS srf_viz_web_core ARCHIVE DESTINATION lib)
  install(DIRECTORY artifacts/web/ DESTINATION share/srf/viz-web)
endif()

# ---------------------------------------------------------------------------
# Terminal viewer (FTXUI 6.1.9: an installed one first, else it is fetched)
if(SRF_BUILD_VIZ_TUI)
  find_package(ftxui 6.1.9 EXACT CONFIG QUIET)  # exact: src/tui/terminal.cpp relies on this version writing the frame only after Render()
  if(NOT ftxui_FOUND)
    include(FetchContent)
    FetchContent_Declare(ftxui
      GIT_REPOSITORY https://github.com/ArthurSonzogni/FTXUI.git
      GIT_TAG v6.1.9
      GIT_SHALLOW TRUE)
    set(FTXUI_BUILD_EXAMPLES OFF CACHE INTERNAL "")
    set(FTXUI_BUILD_DOCS OFF CACHE INTERNAL "")
    set(FTXUI_ENABLE_INSTALL OFF CACHE INTERNAL "")
    FetchContent_MakeAvailable(ftxui)
    message(STATUS "srf-viz: FTXUI v6.1.9 (fetched)")
  endif()

  # TUI 프레임워크 (srf_viz::tui, docs/architecture.md) — App · Window · Component · Bar · State · Dialog · Page · View
  add_library(srf_viz_tui STATIC
    src/tui/style.cpp
    src/tui/frame_patch.cpp
    src/tui/views/figure_view.cpp
    src/tui/bars/state/state.cpp
    src/tui/bars/state/connection_state.cpp
    src/tui/bars/state/app_state.cpp
    src/tui/bars/state/topic_rate_state.cpp
    src/tui/bars/state/state_bar.cpp
    src/tui/bars/state/top_state_bar.cpp
    src/tui/bars/menu/menu_bar.cpp
    src/tui/bars/hint_bar.cpp
    src/tui/menus/menu_item.cpp
    src/tui/menus/action_item.cpp
    src/tui/menus/go_menu.cpp
    src/tui/menus/toggle_item.cpp
    src/tui/menus/menu.cpp
    src/tui/pages/page.cpp
    src/tui/pages/main_menu.cpp
    src/tui/panels/side_panel.cpp
    src/tui/views/text_view.cpp
    src/tui/views/tail_view.cpp
    src/tui/views/map_view.cpp
    src/tui/views/big_number.cpp
    src/tui/views/charts.cpp
    src/tui/views/list_views.cpp
    src/tui/views/panel.cpp
    src/tui/views/spinner.cpp
    src/tui/painter/cell_grid.cpp
    src/tui/painter/dot_canvas.cpp
    src/tui/painter/color_cell.cpp
    src/tui/painter/dot_map_painter.cpp
    src/tui/dialog/dialog.cpp
    src/tui/dialog/confirm_dialog.cpp
    src/tui/dialog/input_dialog.cpp
    src/tui/dialog/select_dialog.cpp
    src/tui/dialog/multi_select_dialog.cpp
    src/tui/dialog/targets_dialog.cpp
    src/tui/dialog/pager_dialog.cpp
    src/tui/dialog/busy_dialog.cpp
    src/tui/dialog/form_dialog.cpp
    src/tui/window.cpp
    src/tui/ui.cpp
    src/tui/app.cpp
    src/tui/terminal.cpp
    src/tui/testing/tui_driver.cpp
    src/tui/launch/command_line.cpp
    src/tui/launch/stderr_redirect.cpp
    src/tui/launch/launcher.cpp)
  add_library(srf_viz::tui ALIAS srf_viz_tui)
  target_include_directories(srf_viz_tui PUBLIC ${SRF_VIZ_INCLUDE})
  target_link_libraries(srf_viz_tui PUBLIC srf_viz::core ftxui::component ftxui::dom ftxui::screen)
  target_compile_options(srf_viz_tui PRIVATE -Wall -Wextra -Wpedantic)
  # 기본 플러그인 (src/tui/plugins/<이름>) — 모델은 src/core/models/<이름>
  add_library(srf_viz_features_tui STATIC
    src/tui/plugins/default_tui_plugins.cpp
    src/tui/plugins/map/map_page.cpp
    src/tui/plugins/map/map_plugin.cpp
    src/tui/plugins/topics/topics_page.cpp
    src/tui/plugins/topics/topics_plugin.cpp
    src/tui/plugins/topics/topics_section.cpp
    src/tui/plugins/log/log_page.cpp
    src/tui/plugins/log/log_alert_state.cpp
    src/tui/plugins/log/log_plugin.cpp
    src/tui/plugins/diagnostics/diagnostic_item.cpp
    src/tui/plugins/diagnostics/diagnostics_page.cpp
    src/tui/plugins/diagnostics/diag_state.cpp
    src/tui/plugins/diagnostics/diagnostics_plugin.cpp
    src/tui/plugins/apps/app_item.cpp
    src/tui/plugins/apps/apps_page.cpp
    src/tui/plugins/apps/app_detail_page.cpp
    src/tui/plugins/apps/apps_plugin.cpp
    src/tui/plugins/apps/apps_section.cpp)
  add_library(srf_viz::features_tui ALIAS srf_viz_features_tui)
  target_include_directories(srf_viz_features_tui PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
  target_link_libraries(srf_viz_features_tui PUBLIC srf_viz::tui)
  target_compile_options(srf_viz_features_tui PRIVATE -Wall -Wextra -Wpedantic)
  if(SRF_BUILD_TESTS)
    # map_score · tui_map_painter (옛 지도 그림) 는 지도가 정보를 잃는지 견주는 데만 쓴다
    add_executable(srf_viz_tui_tests tests/tui/test_framework.cpp tests/tui/test_figures.cpp tests/tui/test_launch.cpp tests/tui/test_expressions.cpp tests/tui/test_screen_facts.cpp
      tools/tui-gallery/map_score.cpp src/tui/painter/tui_map_painter.cpp tests/tui/test_map.cpp tests/tui/test_topics.cpp tests/tui/test_log.cpp tests/tui/test_diagnostics.cpp tests/tui/test_apps.cpp tests/tui/test_e_stop.cpp tests/core/main.cpp)
    target_include_directories(srf_viz_tui_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/tools/tui-gallery)
    target_link_libraries(srf_viz_tui_tests PRIVATE srf_viz::tui srf_viz::features_tui)
    add_test(NAME srf_viz_tui_tests COMMAND srf_viz_tui_tests)
  endif()
  # 터미널 뷰어 (srf-viz 기본 기능만): 프로젝트 viz 는 자기 main 에서 registry 에 플러그인을 더한다
  add_executable(srf_viz_tui_app src/tui/main.cpp)
  set_target_properties(srf_viz_tui_app PROPERTIES OUTPUT_NAME srf_viz_tui RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/tui")
  target_link_libraries(srf_viz_tui_app PRIVATE srf_viz::features_tui)
  install(TARGETS srf_viz_tui_app RUNTIME DESTINATION bin)

  # Project terminal viewer tabs / app (e.g. default-ws/viz/tui): the project brings its own main.
  set(SRF_VIZ_TUI_PROJECT_DIR "" CACHE PATH "Optional project-specific terminal viewer plugin/app directory")
  if(SRF_VIZ_TUI_PROJECT_DIR)
    add_subdirectory(${SRF_VIZ_TUI_PROJECT_DIR} ${CMAKE_CURRENT_BINARY_DIR}/tui/project)
  endif()
  install(TARGETS srf_viz_tui srf_viz_features_tui ARCHIVE DESTINATION lib)
endif()

install(DIRECTORY include/ DESTINATION include)
