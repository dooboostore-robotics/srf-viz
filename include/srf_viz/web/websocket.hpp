#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace srf_viz::web {

class Connection;

// RFC 6455 최소 구현: 텍스트/바이너리/핑/클로즈, 마스킹 필수(클라이언트). 나뉘어 온 메시지 (크롬은 128 KB 부터 나눠 보낸다) 는 부르는 쪽이 잇는다
std::string websocket_accept(const std::string& key);

inline constexpr std::size_t kWebMostIn = 4 * 1024 * 1024;  // 받는 메시지 하나는 여기까지
// 프레임 하나. final 이 아니면 뒤에 opcode 0 으로 이어진다
bool websocket_read_frame(Connection& connection, bool& final, std::uint8_t& opcode, std::vector<std::uint8_t>& payload);
// 큰 메시지의 조각 (게이트웨이 → 브라우저, app.js 가 합친다): [u8 이 값][u32 번호][u32 자리][u32 전체 크기][바이트]. 합친 것이 원래의 메시지다
inline constexpr std::uint8_t kWebPart = 100;  // net::Frame 의 종류와 겹치지 않는다
inline constexpr std::size_t kWebPartSize = 64 * 1024;
inline constexpr std::size_t kWebPartAbove = 256 * 1024;  // 이보다 크면 나눈다
// 브라우저 → 게이트웨이: 로봇을 움직이는 메시지 앞에 붙는 한 바이트. 붙이는 것은 보내는 쪽이 정하고, 붙은 것은 멈춤 뒤에 늦게 오면 버린다 (web_page.hpp)
inline constexpr std::uint8_t kWebMoves = 101;

bool websocket_send_frame(Connection& connection, std::uint8_t opcode, const std::uint8_t* data, std::size_t size);
bool websocket_send_frame(Connection& connection, std::uint8_t opcode, const std::vector<std::uint8_t>& payload);

}  // namespace srf_viz::web
