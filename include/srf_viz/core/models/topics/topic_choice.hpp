#pragma once
// 화면에서 토픽 고르기 (RViz Display 의 Topic 칸): 같은 타입을 내는 토픽의 이름들. Qt 는 qt/topic_picker.hpp, 웹은 src/web/front/src/components/TopicPicker.ts.
#include <string>
#include <vector>

#include "srf_engine/util/json.hpp"

namespace srf_engine {
class Context;
}

namespace srf_viz::core {

// App 의 자기 소개 (srf/apps/<id> 답) 에서 그 App 이 내는 type 의 토픽들. 이름순, 겹치지 않게
[[nodiscard]] std::vector<std::string> topics_of_type(const srf_engine::Json& app_info, const std::string& type);
struct AppInfos {
  std::vector<srf_engine::Json> infos;
  bool asked = false;     // 물을 App 이 있었다
  bool complete = false;  // 물은 App 이 있고 다 답했다
};
// 다른 App 들의 자기 소개. app 이름의 App 들, 비면 닿는 App 모두. 막힌다 (App 마다 서비스 호출)
[[nodiscard]] AppInfos app_infos(srf_engine::Context& context, const std::string& app = {});
struct TopicChoices {
  std::vector<std::string> topics;
  bool complete = true;  // 물은 App 이 다 답했다. 아니면 목록에 없어도 "없다" 고 할 수 없다
};
// app 이름의 App 들 (비면 닿는 App 모두 · 이 App) 이 내는 type 의 토픽들. 막힌다 (App 마다 서비스 호출): 화면 스레드 밖에서
[[nodiscard]] TopicChoices topics_of_type(srf_engine::Context& context, const std::string& type, const std::string& app = {});

}  // namespace srf_viz::core
