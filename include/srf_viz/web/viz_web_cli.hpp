#pragma once

#include <string>

#include "srf_viz/web/viz_web.hpp"

namespace srf_viz::web {

// argc/argv에서 웹 Viz 실행 옵션만 파싱한다.
// --help · --make-certificate 처럼 여기서 할 일이 끝났으면 done=true로 두고 true를 반환한다. 잘못된 값이면 false + error.
bool parse_viz_web_options(int argc, char** argv, VizWebOptions& options, bool& done,
                           std::string& error);

}  // namespace srf_viz::web
