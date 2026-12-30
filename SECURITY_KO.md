# 보안 정책

## 지원하는 버전

`main` 브랜치만 지원한다. 보안 수정은 `main`에 한다. 따로 유지하는 릴리스 브랜치는 없다.

| 버전 | 지원 |
|---|---|
| `main` | 예 |
| 그 밖의 모든 것 | 아니오 |

## 취약점 알리기

취약점은 공개 이슈, pull request, discussion이 아니라 **비공개로** 알려 주세요.

1. 이 저장소의 [Security 탭](https://github.com/dooboostore-robotics/srf-viz/security)을 연다.
2. **Report a vulnerability**를 눌러 비공개 보안 권고를 연다
   ([바로 가기](https://github.com/dooboostore-robotics/srf-viz/security/advisories/new)).
3. 무엇이 문제인지, 어느 부분과 어느 버전(커밋)인지, 어떻게 다시 일으키는지, 어떤 피해가 있는지 적는다.

비공개로 알릴 수 없으면, 취약점의 내용은 **적지 말고** 비공개 연락처를 묻는 이슈를 열거나
[dooboostore-robotics](https://github.com/dooboostore-robotics) GitHub 조직을 통해 관리자에게 연락한다.

알린 것을 받았다고 답하고, 살피는 동안 소식을 전하며, 원하지 않는다고 하지 않으면 권고에 이름을 적는다.
공개하기 전에 고친 것을 낼 시간을 주세요.

srf 로봇은 진짜 하드웨어를 움직인다: 원격 조종이나 코드 실행을 허락하는 취약점은
(예를 들어 peer 네트워크나 웹 뷰어를 통해) 몸이 있는 세상에 피해를 줄 수 있다.

## 네트워크에 연 웹 뷰어

웹 뷰어는 `--https FOLDER`로 켜지 않으면 암호화하지 않는 HTTP로 말한다 ([docs/web.md](docs/web_KO.md#https)). HTTPS로 켜면:

- TLS 1.2 이상이다. 같은 포트에 평문 HTTP로 오면 https로 돌려보내기만 한다. PIN은 똑같이 묻는다.
- 비밀은 그 폴더의 `server.key` 하나다. 다른 사용자가 읽을 수 있으면 뷰어가 켜지지 않고, 보내거나 찍거나 로그에 남기지 않는다. 이것을 가진 사람은 그 `authority.crt`를 믿는 휴대폰에게 이 뷰어인 척할 수 있다: 그때는 휴대폰에서 프로파일을 지우고 폴더를 새로 만든다.
- 발급자의 열쇠는 어디에도 쓰지 않는다. `authority.crt`는 공개이고, 포트에 닿는 누구에게나 로그인 전에 준다(`/certificate`). 내려받은 것은 믿기 전에 지문을 견준다.
