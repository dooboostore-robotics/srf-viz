#pragma once
#include <string>

std::string make_test_certificate();         // 새 임시 폴더에. 만드는 것 자체도 본다
void test_tls(const std::string& folder);  // HTTPS 에만 있는 것 (나머지는 test_web.cpp 의 묶음이 평문 · TLS 로 두 번 돈다)
