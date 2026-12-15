<div align="center">

<img src="../../src/resources/9ns-mark.svg" alt="9NS" width="128" height="128">

# 9NS

**Windows용 고급 시스템 DNS 클라이언트**

[English](../../README.md) · [العربية](README.ar.md) · [Deutsch](README.de.md) · [Español](README.es.md) · [فارسی](README.fa.md) · [Français](README.fr.md) · [हिन्दी](README.hi.md) · [Հայերեն](README.hy.md) · [日本語](README.ja.md) · **한국어** · [Bahasa Melayu](README.ms.md) · [Русский](README.ru.md) · [Türkçe](README.tr.md) · [简体中文](README.zh_CN.md)

</div>

## 개요

**9NS**는 Windows 10 및 11(x64)에서 동작하는 DNS 클라이언트이자 프록시 및 라우팅 엔진입니다. 로컬 53번 포트로 시스템 DNS 요청을 받아 필터 규칙과 전송 설정에 따라 지정한 상위 서버나 서버 풀로 전달합니다.

설치, 업그레이드, 무인 설치, 복구 및 제거 방법은 [install.md](../install/install.ko.md) 문서를 참조하세요.

## 주요 기능

- DoH, DoT, DoQ, DNSCrypt, ODoH를 통한 암호화 DNS와 평문 DNS를 지원합니다.
- 장애 조치, 가장 빠른 서버, 순환 또는 무작위 방식으로 상위 서버와 풀을 선택합니다.
- 도메인 패턴과 쿼리 유형에 따라 요청을 전달하거나 차단합니다. hosts 파일과 차단 목록도 가져올 수 있습니다.
- DNSSEC로 응답을 검증하고 안전, 미보호, 유효하지 않음, 판정 불가 상태를 표시합니다.
- IPv4 및 IPv6 루프백을 지원하고 여러 인터페이스에서 DNS 유출을 줄입니다. 비정상 종료 시 감시 프로세스가 어댑터 DNS 설정을 복원할 수 있습니다.
- 실시간 쿼리 기록을 검색하고 필터링하며 원본 패킷, 디코딩 결과, 응답 시간을 확인합니다.
- 공개 리졸버와 릴레이를 검색, 정렬, 필터링하고 지연 시간을 비교합니다. 가져온 목록은 웹에서 다시 새로 고칠 때까지 기존 목록을 대체합니다.
- 선택적으로 Windows 백그라운드 서비스, 커널 DNS 보호 드라이버 또는 루프백에서만 연결을 받는 SOCKS/HTTP CONNECT 전달 프록시를 사용할 수 있습니다.

프로토콜, 화면 도구, 목록 가져오기 및 프록시 제한 사항은 [features.md](../features/features.md) 문서를 참조하세요.

## 요구 사항

- Windows 10 또는 11(x64).
- 로컬 DNS와 네트워크 어댑터를 관리하기 위한 관리자 권한.
- 선택 사항인 커널 드라이버에는 Windows Driver Kit와 신뢰할 수 있는 서명 인증서 또는 테스트 서명 설정이 필요합니다.

## 빌드

CMake, Ninja, Qt 6.12.1, GCC 16.2.x, C++26, OpenSSL, libsodium, nlohmann-json을 준비한 후 MSYS2 UCRT64 셸에서 프로젝트 루트로 이동해 다음 명령을 실행하세요.

```bash
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR="$(cygpath -m "$MSYSTEM_PREFIX")"
cmake --build build-win
```

Linux에서는 [scripts/setup-mxe-cross.sh](../../scripts/setup-mxe-cross.sh) 스크립트가 MXE로 Qt 의존성을 빌드하고 앱과 테스트를 Windows용으로 교차 컴파일한 후 Wine에서 CTest를 실행합니다. 빌드, 테스트, 패키징은 [CONTRIBUTING.md](../../CONTRIBUTING.md) 문서를 참조하세요.

## 설정

설정은 `%ProgramData%\9NS\config.json` 파일에 저장됩니다. 선택적 프록시 설정을 포함한 전체 예시는 [src/config/config.example.json](../../src/config/config.example.json) 파일에서 확인하세요.

첫 실행 마법사는 설정을 저장한 뒤 DNS 엔진을 시작할지 묻습니다. 목록 끝에는 편집할 수 있는 기본 규칙을 추가합니다. DNS 설정에서 수동 테스트에 사용할 호스트 이름과 동시에 검사할 서버 수를 변경할 수 있습니다.

리졸버 브라우저는 [DNSCrypt](https://github.com/DNSCrypt/dnscrypt-resolvers) 공식 공개 리졸버 및 릴레이 저장소와 동기화합니다. 최대 8 MiB 크기의 Markdown(`.md` 또는 `.markdown`), CSV, TXT 파일을 가져올 수 있습니다. 각 항목에는 유효한 `sdns://` 스탬프가 필요합니다.

## 설치 및 제거

설치 마법사와 명령줄 도구에서 설치, 업그레이드, 복구 및 제거를 지원합니다. 사전 요구 사항, 명령줄 옵션, 데이터 보존 및 복구 방법은 [install.md](../install/install.ko.md) 문서를 참조하세요.

## 후원

9NS는 무료 오픈 소스 소프트웨어입니다. 비트코인으로 유지 보수를 후원할 수 있습니다.

**BTC (Native SegWit / bech32)**

```
bc1qe0fg8qsc6n7ffke22qz38727e0nxnersq0en2u
```

앱의 **9NS 정보** 메뉴와 공개 리졸버 브라우저의 **후원** 버튼에서도 같은 주소를 확인할 수 있습니다.

---

## 라이선스

9NS는 GNU Affero General Public License v3.0에 따라 배포됩니다. 자세한 내용은 [LICENSE](../../LICENSE) 파일을 참조하세요.
