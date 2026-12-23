#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace srf_viz::web {

// RFC 6455 최소 구현: 텍스트/바이너리/핑/클로즈, 프래그먼트 없음, 마스킹 필수(클라이언트).
std::string websocket_accept(const std::string& key);

bool websocket_read_frame(int fd, std::uint8_t& opcode, std::vector<std::uint8_t>& payload);
// 큰 메시지의 조각 (게이트웨이 → 브라우저, app.js 가 합친다): [u8 이 값][u32 번호][u32 자리][u32 전체 크기][바이트]. 합친 것이 원래의 메시지다
inline constexpr std::uint8_t kWebPart = 100;  // net::Frame 의 종류와 겹치지 않는다
inline constexpr std::size_t kWebPartSize = 64 * 1024;
inline constexpr std::size_t kWebPartAbove = 256 * 1024;  // 이보다 크면 나눈다

bool websocket_send_frame(int fd, std::uint8_t opcode, const std::uint8_t* data, std::size_t size);
bool websocket_send_frame(int fd, std::uint8_t opcode, const std::vector<std::uint8_t>& payload);

}  // namespace srf_viz::web
