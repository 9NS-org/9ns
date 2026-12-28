<div align="center">

<img src="../../src/resources/9ns-mark.svg" alt="9NS" width="128" height="128">

# 9NS

**Windows 및 Linux용 고급 시스템 DNS 클라이언트**

[English](../../README.md) · [العربية](README.ar.md) · [Deutsch](README.de.md) · [Español](README.es.md) · [فارسی](README.fa.md) · [Français](README.fr.md) · [हिन्दी](README.hi.md) · [Հայերեն](README.hy.md) · [日本語](README.ja.md) · **한국어** · [Bahasa Melayu](README.ms.md) · [Русский](README.ru.md) · [Türkçe](README.tr.md) · [简体中文](README.zh_CN.md)

</div>

<div align="center">
  <img src="../Main.png" alt="Logs, DNS, Settings 사이드바와 DNS Servers 표가 보이는 9NS 기본 창" width="900">
</div>

## 개요

**9NS**는 Windows 10 및 11(x64)과 Linux(x86_64)에서 동작하는 DNS 클라이언트이자 프록시 및 라우팅 엔진입니다. 로컬 53번 포트로 시스템 DNS 요청을 받아 구성 가능한 상위 서버, 암호화 전송, 서버 풀, 필터 규칙을 통해 요청을 라우팅합니다.

설치, 업그레이드, 무인 설치, 복구 및 제거 방법은 [install.md](../install/install.ko.md) 문서를 참조하세요.

## 주요 기능

- **암호화 DNS:** DNS over HTTPS (DoH), HTTP/3 기반 DoH (DoH3 유형은 저장되지만 아직 구현되지 않음), DNS over TLS (DoT), DNS over QUIC (DoQ), DNSCrypt, Oblivious DoH (ODoH). 평문 DNS도 사용할 수 있습니다.
- **리졸버 선택:** 장애 조치, 가장 빠른 서버, 순환 또는 무작위 방식으로 상위 서버와 풀을 구성합니다. 상위 서버별 EDNS 옵션으로 페이로드 크기, 클라이언트 서브넷 접두사, NSID, 쿠키, 사용자 지정 옵션을 지정할 수 있습니다.
- **규칙 및 필터링:** 도메인 패턴과 쿼리 유형에 따라 요청을 전달하거나 차단합니다. hosts 파일과 차단 목록도 가져올 수 있습니다.
- **DNSSEC:** 보안 상위 응답을 검증하고 안전, 미보호, 유효하지 않음, 판정 불가 상태를 보고합니다.
- **개인정보 보호:** 듀얼 스택 루프백, 멀티홈 환경의 DNS 유출 완화, 비정상 종료 후 어댑터 DNS를 복원할 수 있는 감시 프로세스. 선택적 DNS 정책으로 주입된 DNS를 가로채고, 시스템 TCP DNS를 차단하며, 캡티브 포털 로그인 동안 로컬 DNS를 우회할 수 있습니다.
- **쿼리 도구:** 실시간 쿼리 기록을 검토하고, 디코딩된 패킷과 원본 패킷을 검사하고, 결과를 검색·필터링하고, 지연 시간을 확인합니다.
- **리졸버 브라우저:** 공개 리졸버와 릴레이를 검색하고, 지연 시간을 측정하고, 정렬·필터링하고, Markdown, CSV, TXT 목록을 가져옵니다. 가져온 목록은 웹에서 새로 고칠 때까지 표시된 카탈로그를 대체합니다.
- **선택적 통합:** Windows 백그라운드 서비스 또는 Linux systemd 리졸버를 실행하고, 커널 DNS 보호 드라이버를 활성화하고, 루프백 전용 SOCKS/HTTP CONNECT 전달 프록시를 제공할 수 있습니다.
- **[Personal DNS Servers](../dnsserver/SERVER.md):** SSH로 Linux 리졸버를 설치하고 관리합니다.
- **DNS Checker:** 9NS 엔진이 실행 중일 때 URL 또는 호스트 이름을 입력하세요.

프로토콜, 화면 도구, 목록 가져오기 및 프록시 제한 사항은 [features.md](../features/features.ko.md) 문서를 참조하세요.

## 요구 사항

### Windows

- Windows 10 또는 11(x64).
- 로컬 DNS와 네트워크 어댑터를 관리하기 위한 관리자 권한.
- 선택 사항인 커널 드라이버에는 Windows Driver Kit와 신뢰할 수 있는 서명 인증서 또는 테스트 서명 설정이 필요합니다.

### Linux

- systemd를 갖춘 x86_64 배포판(Debian, Ubuntu, Fedora, RHEL이 공식 대상).
- Qt 6.12.1, QUIC 및 HPKE가 포함된 OpenSSL 3, libsodium, libcurl, libsystemd.
- 53번 포트에서 동봉된 `9ns.service`를 실행하려면 관리자 권한이 필요합니다. 데스크톱 앱은 일반 사용자로 실행되며 1053번 포트에서 미리 봅니다.

## 빌드

MSYS2 UCRT64 셸에서 CMake, Ninja, Qt 6.12.1, GCC 16.2.x, C++26, OpenSSL, libsodium, libssh, nlohmann-json을 준비한 후 빌드하세요.

```bash
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR="$(cygpath -m "$MSYSTEM_PREFIX")"
cmake --build build-win
```

Linux에서는 동일한 고정 도구 체인으로 CMake, Ninja를 사용해 네이티브로 빌드합니다.

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

`-DNS9_FORMAT=DEB` 또는 `-DNS9_FORMAT=RPM`과 `cpack`로 `9ns_1.5.7_amd64.deb` 또는 `9ns-1.5.7.x86_64.rpm`을 만듭니다. 전체 도구 체인 고정 및 패키징 규칙은 [CONTRIBUTING.md](../../CONTRIBUTING.md) 문서를 참조하세요.

Linux에서 네이티브 빌드에는 [scripts/setup-mxe-cross.sh](../../scripts/setup-mxe-cross.sh)가 더 이상 필요하지 않습니다. Linux에서 Windows 바이너리를 교차 빌드할 때만 남아 있습니다. 빌드, 테스트, 패키징은 [CONTRIBUTING.md](../../CONTRIBUTING.md) 문서를 참조하세요.

## 설정

Windows에서는 애플리케이션 설정이 `%ProgramData%\9NS\config.json`에 저장됩니다. Linux에서는 서비스 프로필이 `/etc/9ns/config.json`, 데스크톱 미리 보기가 `~/.config/9ns/config.json`입니다. 선택적 프록시 설정을 포함한 전체 예시는 [src/config/config.example.json](../../src/config/config.example.json) 파일에서 확인하세요.

### 첫 실행 및 DNS 설정

첫 실행 마법사를 완료하면 `config.json`에 `"First start wizard": true`가 저장됩니다. 취소하면 파일이 그대로 유지되고 다음 시작 시 마법사가 다시 나타납니다. 이 표시 없는 구성이 이미 있으면 바꾸기 전에 9NS가 확인합니다. 저장과 엔진 시작은 별개의 선택입니다. 마법사는 편집 가능한 **기본** 규칙을 추가합니다. 처음에는 모두 일치(`*`)이며 현재 기본 서버나 풀을 사용합니다. 규칙 화면에서 맨 아래에 남아 삭제할 수 없으며 새 규칙은 그 위에 들어갑니다.

**설정 → DNS → 검증 및 진단**에서 **테스트 호스트 이름**(`test_hostname`) 기본값은 `example.com`입니다. 테스트 대상 서버에 이 이름이 전송되므로 공개 호스트 이름을 사용하세요. **동시 서버 검사**(`concurrent_server_checks`) 기본값은 10(범위 1~64)입니다. 공개 리졸버 브라우저에서 이 한도를 넘는 검사는 빈 슬롯을 기다립니다. 새 수동 테스트 전에 저장하세요. 이 설정은 자동 가장 빠른 풀 검사에는 적용되지 않습니다.

**DNS 보호** 그룹에는 네 개의 옵트인 설정이 있습니다(모두 기본값 `false`).

- `clear_dns_cache_on_change`는 변경된 구성을 저장, 가져오거나 다시 읽은 후 실행 중인 데스크톱 리졸버의 응답 캐시를 비우고 Windows DNS 클라이언트 캐시 비우기를 시도합니다. 초안 편집, 쓰기 실패, 변경 없는 저장은 어느 캐시도 비우지 않습니다. Windows 서비스에는 자체 캐시가 있으며 다시 시작 시 저장된 설정을 읽습니다.
- `intercept_injected_dns`는 서드파티 필터가 원격 리졸버 쪽으로 DNS를 주입하지 못하도록 UDP 53번 포트를 9NS로 강제합니다. 선택적 NineNsFlt 커널 DNS 보호가 강제합니다.
- `block_system_dns_tcp`는 시스템 리졸버에서 비루프백 대상으로 가는 평문 DNS over TCP를 차단합니다. 루프백은 계속 허용됩니다. NineNsFlt 드라이버도 강제합니다.
- `captive_portal_and_local_bypass`는 캡티브 포털을 감지하고 로컬 이름(및 포털 로그인 트래픽)을 포털 세션당 최대 5분 동안 어댑터 DNS로 라우팅합니다.

**설정 → 일반 → 쿼리 로그**에는 사용자별 표시 환경 설정(쿼리 로그 표시/숨기기 및 기본 상태 필터)이 있습니다. 이 값들은 사용자 설정에 저장되며 `config.json`에는 들어가지 않습니다.

리졸버 브라우저는 공식 [DNSCrypt 공개 리졸버 및 릴레이 저장소](https://github.com/DNSCrypt/dnscrypt-resolvers)와 동기화합니다. 사용자 가져오기는 Markdown(`.md`/`.markdown`), CSV, TXT 파일을 최대 8 MiB까지 허용하며 각 레코드에 유효한 `sdns://` 스탬프가 필요합니다.

## 설치 및 제거

Windows에서는 기본 설치 마법사(`9NS-Setup-1.5.7.exe`)와 MSI 패키지(`9NS-Setup-1.5.7.msi`)가 설치, 업그레이드, 복구 및 제거를 지원합니다. 휴대용 ZIP(`9ns-windows-x64.zip`)도 제공됩니다.

Linux에서는 배포판 패키지를 `sudo apt install ./9ns_1.5.7_amd64.deb` 또는 `sudo dnf install ./9ns-1.5.7.x86_64.rpm`으로 설치합니다. 패키지에는 데스크톱 앱(`/usr/bin/9ns`), 헤드리스 리졸버(`/usr/libexec/9ns/9nsd`), 두 개의 systemd 유닛이 들어 있습니다. 설치 시 아무것도 활성화하거나 시작하지 않습니다. `/usr/share/9ns/config.json` 샘플에서 `/etc/9ns/config.json`을 만든 뒤 `sudo systemctl enable --now 9ns.service`를 실행하세요. 별도의 `9ns-dns.service`는 옵트인이며 호스트 DNS를 리졸버로향하게 합니다.

사전 요구 사항, 명령줄 옵션, 데이터 보존 및 복구 방법은 [install.md](../install/install.ko.md) 문서를 참조하세요.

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

