# 토픽 보기: 그래프의 토픽 목록 · 고른 토픽 하나만 형식 없이 구독 (빈도 · 크기 · 개수 · JSON). core 모델 + 화면별 부분.
list(APPEND SRF_VIZ_CORE_FEATURE_SOURCES
  src/core/models/topics/pretty_json.cpp
  src/core/models/topics/topic_catalog.cpp
  src/core/models/topics/topic_detail.cpp
  src/core/models/topics/topic_choice.cpp
  src/core/models/topics/topic_probe.cpp
  src/core/models/topics/topics_model.cpp)
list(APPEND SRF_VIZ_CORE_FEATURE_TESTS tests/core/test_topics.cpp)
list(APPEND SRF_VIZ_TUI_FEATURE_SOURCES
  features/topics/tui/topics_page.cpp
  features/topics/tui/topics_plugin.cpp
  features/topics/tui/topics_section.cpp)
list(APPEND SRF_VIZ_TUI_FEATURE_TESTS tests/tui/test_topics.cpp)
