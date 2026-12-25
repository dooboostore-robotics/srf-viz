#pragma once
// 화면의 글: 소스는 영어, 한국어는 lang/ko.json. tr("…") 은 형식, i18n::text("…", 값) 은 완성된 글.
//   Qt 의 QObject::tr 도 같은 표를 쓴다 (qt/translator.hpp)
#include "srf_engine/util/i18n.hpp"

namespace srf_viz {
namespace i18n = srf_engine::i18n;
using srf_engine::i18n::tr;
}  // namespace srf_viz
