# Apps (웹 탭 · Qt 탭): 붙은 App 들 · 연결마다 왕복 지연 · 속도 — srf-engine 의 srf/apps 토픽 · srf/apps/<id> 서비스.
# 각 화면의 소스를 srf-viz 코어 플러그인 묶음에 넣는다, 그래서 register_*_plugins 의 "apps" 로 켠다.
# Qt · 터미널 패널이 같이 쓰는 모델: srf_viz::apps (apps_view.hpp)
add_library(srf_viz_apps STATIC apps_view.cpp apps_view.hpp)
add_library(srf_viz::apps ALIAS srf_viz_apps)
target_include_directories(srf_viz_apps PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}> $<INSTALL_INTERFACE:include/srf_viz/plugins/apps> ${SRF_VIZ_INCLUDE})
target_link_libraries(srf_viz_apps PUBLIC srf_viz::core srf_engine::srf_engine)
target_compile_options(srf_viz_apps PRIVATE -Wall -Wextra -Wpedantic)
install(TARGETS srf_viz_apps ARCHIVE DESTINATION lib)
install(FILES apps_view.hpp DESTINATION include/srf_viz/plugins/apps)

if(TARGET srf_viz_qt_plugins)
  target_sources(srf_viz_qt_plugins PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/qt/apps_qt_plugin.cpp
                                            ${CMAKE_CURRENT_SOURCE_DIR}/qt/apps_qt_plugin.hpp)
  target_include_directories(srf_viz_qt_plugins PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/qt>)
  target_link_libraries(srf_viz_qt_plugins PUBLIC srf_viz::apps)
endif()


if(TARGET srf_viz_web_core)
  target_sources(srf_viz_web_core PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/web/apps_web_plugin.cpp)
  target_include_directories(srf_viz_web_core PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/web>)
  target_compile_definitions(srf_viz_web_core PRIVATE SRF_VIZ_APPS_WWW="${CMAKE_CURRENT_SOURCE_DIR}/web/www")
  install(DIRECTORY web/www/ DESTINATION share/srf/viz-web)  # 설치본은 코어 www 와 한 폴더
endif()
