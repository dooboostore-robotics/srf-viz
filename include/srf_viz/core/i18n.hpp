#pragma once
// 화면의 글: 소스에는 키, 글은 artifacts/lang/*.yaml. tr("키") 는 글 그대로, i18n::text("키", 값) 은 값을 넣은 글.
//   Qt 의 QObject::tr 도 같은 표를 쓴다 (qt/translator.hpp)
#include "srf_engine/util/i18n/text.hpp"

namespace srf_viz {
namespace i18n = srf_engine::i18n;
using srf_engine::i18n::tr;
}  // namespace srf_viz
