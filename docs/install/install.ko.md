# 설치, 업그레이드, 복구 및 제거

[English](install.md) · [العربية](install.ar.md) · [Deutsch](install.de.md) · [Español](install.es.md) · [فارسی](install.fa.md) · [Français](install.fr.md) · [हिन्दी](install.hi.md) · [Հայերեն](install.hy.md) · [日本語](install.ja.md) · **한국어** · [Bahasa Melayu](install.ms.md) · [Русский](install.ru.md) · [Türkçe](install.tr.md) · [简体中文](install.zh_CN.md)

[9NS · README](../readme/README.ko.md)

이 안내서는 모든 Windows 사용자용 기본 설치 프로그램 `9NS-Setup-1.5.5.exe`, MSI 패키지 `9NS-Setup-1.5.5.msi`, 휴대용 아카이브 `9ns-windows-x64.zip`, 기본 Linux 패키지 `9ns_1.5.5_amd64.deb`, `9ns-1.5.5.x86_64.rpm` 및 AppImage를 다룹니다. Windows 마법사와 명령줄 옵션은 선택 사항인 Inno Setup 스크립트와 별개입니다.

## Linux 패키지

Debian과 RPM 패키지는 동일한 내용을 설치합니다:

| 경로 | 용도 |
| --- | --- |
| `/usr/bin/9ns` | Qt 데스크톱 애플리케이션. 일반 사용자로 실행합니다. |
| `/usr/libexec/9ns/9nsd` | `9ns.service`가 사용하는 헤드리스 리졸버. |
| `/usr/libexec/9ns/9ns-dns` | `9ns-dns.service`가 구동하는 선택적 호스트 DNS 재정의 도우미. |
| `/usr/lib/systemd/system/9ns.service` | 시스템 리졸버 유닛. |
| `/usr/lib/systemd/system/9ns-dns.service` | 호스트 DNS를 리졸버로 향하게 하는 옵트인 유닛. |
| `/usr/share/9ns/config.json` | 서비스 프로필 샘플. |
| `/usr/share/applications/9ns.desktop`, `/usr/share/icons/hicolor/scalable/apps/9ns.svg` | 데스크톱 항목과 아이콘. |
| `/usr/share/doc/9ns/copyright` | AGPL-3.0 라이선스 본문. |

`sudo apt install ./9ns_1.5.5_amd64.deb` 또는 `sudo dnf install ./9ns-1.5.5.x86_64.rpm`으로 설치합니다. 설치 시 유닛을 활성화하거나 시작하지 않으며 `/etc/resolv.conf`를 건드리지 않습니다.

### 시스템 서비스 구성 및 시작

```bash
sudo install -d -m 0700 /etc/9ns
sudo install -o root -g root -m 0600 /usr/share/9ns/config.json /etc/9ns/config.json
sudo systemctl enable --now 9ns.service
systemctl status 9ns.service
```

서비스는 `CAP_NET_BIND_SERVICE`가 있는 동적 권한 없는 사용자로 실행되며, systemd 자격 증명을 통해 프로필을 읽고 systemd에 준비 상태를 보고합니다. `/etc/9ns/config.json`이 없으면 시작을 거부합니다. 아무것도 시작하지 않고 프로필을 검증하려면 `/usr/libexec/9ns/9nsd --check /etc/9ns/config.json`을 사용하세요.

데스크톱 애플리케이션은 자체 미리 보기 구성을 `~/.config/9ns/config.json`에 작성하고 1053번 포트에서 수신하므로 서비스와 충돌하지 않습니다. 서비스 프로필의 `system_dns: true`만 시스템 라우팅을 요청합니다.

### 선택적 호스트 DNS

`9ns-dns.service`는 기본적으로 비활성화되어 있습니다. 호스트 DNS를 9NS로 라우팅하려면:

```bash
sudo systemctl enable --now 9ns-dns.service
```

`/etc/9ns/dns-override.conf`를 작성하며 자신이 만들지 않은 파일은 건드리지 않습니다. 중지하면 이전 리졸버 동작으로 복원됩니다.

### 업그레이드 및 제거

```bash
sudo apt install ./9ns_1.5.5_amd64.deb   # 또는: sudo dnf upgrade -y ./9ns-1.5.5.x86_64.rpm
sudo apt remove 9ns                        # 또는: sudo dnf remove 9ns
```

업그레이드는 도우미를 교체하기 전에 서비스를 중지하고 검토를 위해 중지된 상태로 둡니다. 제거는 두 유닛을 모두 중지하고 재정의를 제거하며 `/etc/9ns/`와 데스크톱 애플리케이션의 `~/.config/9ns/`는 그대로 둡니다.

### 기타 Linux 아티팩트

일치하는 DEB/RPM이 없는 배포판을 위해 AppImage(`9ns-1.5.5-x86_64.AppImage`)도 제공합니다. 실행 권한을 부여하고 직접 실행하세요. systemd에는 등록되지 않습니다. Windows용 휴대용 아카이브 `9ns-windows-x64.zip`은 설치 생성기와 수동 배포에 사용되는 빌드 산출물입니다. 일반 사용에는 기본 설치 프로그램을 권장합니다.

## Windows 설치 프로그램

두 개의 기본 패키지가 제공됩니다: `9NS-Setup-1.5.5.exe`(아래에 설명된 마법사 및 명령줄 설치 프로그램)와 `9NS-Setup-1.5.5.msi`(기업 배포용 MSI 래퍼). MSI는 `INSTALLSERVICE` 및 `INSTALLDRIVER` 속성을 노출하며 EXE와 동일한 구성 요소 기본값을 따릅니다. 대화형 설치에는 EXE를, 배포 도구가 MSI를 요구할 때는 MSI를 사용하세요.

## 요구 사항

- Windows 10 또는 11(x64).
- 설치 프로그램이 관리자 권한을 요청합니다.
- 선택 사항인 DNS 보호 드라이버는 Windows 서명 요건을 충족해야 합니다. 보안 위험을 이해하고 수용할 때만 테스트 서명을 켜세요.

Windows와 x64 호환성, 기본 `tar.exe`, 설치 경로, 권한, 여유 공간, 실행 중인 9NS 프로세스와 서비스를 확인합니다.

## 설치

1. `9NS-Setup-1.5.5.exe` 파일을 실행하고 라이선스를 검토하세요.
2. 기본 설정은 **Typical**, 경로와 구성 요소를 직접 선택하려면 **Custom** 을 선택하세요.
3. 선택 내용을 검토하고 기다리세요. 실행 옵션을 켜고 **Finish** 를 누를 때만 앱이 열립니다.

새 설치에서는 바탕 화면과 시작 메뉴 바로 가기가 기본 선택됩니다. 백그라운드 서비스와 커널 DNS 보호는 기본 해제됩니다. 드라이버 설치에는 호환되는 서명 드라이버 또는 적절히 설정한 테스트 PC가 필요합니다.

앱의 첫 실행 마법사는 설치 프로그램과 별개입니다. 앱에서 **Finish** 를 선택해 설정을 저장한 뒤 DNS 엔진을 시작할지 정하세요. 취소하면 설정 파일은 그대로 유지됩니다. 이전 설치에서 유효한 구성이 남아 있지만 완료 표시가 없으면 바꾸기 전에 앱에서 확인을 요청합니다.

### 기존 설치 업그레이드

업그레이드 전에 알림 영역에서 9NS를 종료하고 서비스를 정상적으로 중지해 어댑터 DNS를 복원하세요. 커널 드라이버를 다시 설치하기 전에는 `NineNsFlt` 를 중지하세요. 일반 설치는 실행 중인 앱과 서비스를 강제 종료하지 않습니다.

등록된 폴더에서 업데이트합니다. `%ProgramData%\9NS` 의 설정과 DNS 백업, 설치 폴더 최상위의 `config.json` 을 유지합니다. 선택을 해제한 구성 요소도 남습니다. 서비스 경로 변경 시 계정, 시작 및 복구 설정이 유지됩니다. 새 서비스는 다음 Windows 부팅 때 시작됩니다.

### 실패 시 복구

파일 교체 전에 대상 파일을 복구 매니페스트에 기록합니다. `9ns.exe` 복사 전에도 재시도할 수 있습니다. 새로 생긴 파일을 포함해 관리 대상이 아닌 파일은 보존합니다.

**자동 롤백은 없습니다.** 일부 파일은 이미 변경되었을 수 있습니다. 매니페스트를 보관하고 원인을 해결한 뒤 다시 실행하세요. 새 서비스 설치 실패 시 취소를 시도하고 삭제 요청 여부 또는 상태 미확인을 보고합니다. Windows는 서비스가 중지되고 핸들이 닫힐 때까지 삭제를 보류할 수 있습니다.

설치 프로그램은 서비스 시작, Windows 재시작, 테스트 서명 활성화 또는 보안 부팅 비활성화를 수행하지 않습니다.

## 무인 설치 및 명령줄 옵션

관리자 PowerShell에서 실행하세요. `/silent` 설치에는 `/acceptlicense` 가 필요합니다. UAC는 유지되고 `/launch=yes` 를 지정해도 앱은 실행되지 않습니다.

```powershell
$setup = Start-Process -FilePath .\9NS-Setup-1.5.5.exe -ArgumentList @(
    '/silent', '/acceptlicense', '/service=yes', '/driver=no',
    '/desktop=no', '/startmenu=yes'
) -Wait -PassThru
$setup.ExitCode
```

옵션은 대소문자를 구분하지 않으며 한 번씩만 지정할 수 있습니다.

| 옵션 | 기능 |
| --- | --- |
| `/silent` | 화면 숨기기. 설치에는 `/acceptlicense` 가 필요합니다. |
| `/uninstall` | 등록된 설치 제거. |
| `/repair` | 파일을 다시 풀어 복구. |
| `/keepdata=yes\|no` | 제거 시 데이터 유지. (기본값 `yes`) |
| `/acceptlicense` | 동봉한 AGPL v3 동의. |
| `/dir=<absolute folder>` | 등록된 폴더 또는 새 설치 시 `Program Files\9NS`. |
| `/log=<absolute file>` | 기존 폴더에 UTF-8 로그를 새로 만듭니다. 기존 파일은 덮어쓰지 않습니다. |
| `/desktop=yes\|no` | 바탕 화면 바로 가기. (기본값 `yes`) |
| `/startmenu=yes\|no` | 시작 메뉴 바로 가기. (기본값 `yes`) |
| `/service=yes\|no` | 백그라운드 서비스 등록. (기본값 `no`) |
| `/driver=yes\|no` | DNS 보호 드라이버 설치. (기본값 `no`) |
| `/launch=yes\|no` | 완료 후 실행. 자동 설치 모드에서는 항상 꺼집니다. (기본값 `yes`) |
| `/help`, `/?` | 도움말 표시. `/silent /help` 는 대화 상자 없이 출력합니다. |

공백이 포함된 인수는 `"/dir=C:\Program Files\9NS"` 처럼 전체를 따옴표로 묶으세요.

기본 로그 `%TEMP%\9NS-Setup-<random>.log` 는 고유한 이름으로 단계, 사전 검사 실패 및 통합 경고를 기록합니다. 경로는 완료 화면과 콘솔에 표시됩니다.

설치 프로그램 종료 코드:

| 코드 | 기능 |
| --- | --- |
| `0` | 성공 |
| `1` | 설치 또는 로그 실패 |
| `2` | 잘못된 명령줄 |
| `3` | 사전 검사 실패 |
| `4` | 핵심 파일 설치 완료. 통합 또는 로그 경고가 있어 서비스와 드라이버 설치 여부를 로그에서 확인해야 합니다. |
| `1602` | 취소됨 |

`/uninstall` 은 `/repair` 또는 구성 요소 옵션과 함께 사용할 수 없습니다. `/dir` 은 등록된 폴더와 일치해야 합니다. 자동 제거에는 `/acceptlicense` 가 필요 없습니다.

## 제거

Windows **설치된 앱** 또는 **프로그램 추가/제거** → **9NS** → **제거** 를 선택하거나 등록 폴더에서 `uninstall.exe /uninstall` 를 실행하세요. 관리자 권한을 요청하며 설정, 로그와 DNS 백업은 기본적으로 유지합니다.

설치 등록 정보와 유효한 파일 소유권 매니페스트가 필요합니다. 매니페스트가 없거나 읽을 수 없으면 사전 검사에서 중단하며 전체 폴더를 삭제하지 않습니다.

다음 예제는 지원되는 실행 데이터도 삭제합니다.

```powershell
$remove = Start-Process -FilePath '.\uninstall.exe' -ArgumentList @(
    '/uninstall', '/silent', '/keepdata=no', '/log=C:\temp\9ns-uninstall.log'
) -Wait -PassThru
$remove.ExitCode
```

로그 폴더는 이미 있어야 하며 로그 파일은 새 파일이어야 합니다. Windows 자동 제거는 기본적으로 데이터를 유지합니다.

설치된 앱 화면을 닫고 서비스를 중지 및 삭제한 뒤 감시 프로세스 종료를 기다립니다. 파일 제거 전에 `9ns.exe --restore-dns` 를 실행합니다. 드라이버 서비스와 확인된 패키지, 공유 바로 가기, 현재 사용자의 `HKCU\Software\9NS`, 매니페스트에 등록된 파일과 빈 폴더를 정리합니다. 파일을 성공적으로 지운 후에만 프로그램 목록 등록(ARP)을 삭제합니다. `uninstall.exe` 삭제에 재부팅이 필요하면 보고서와 로그에 표시합니다.

알 수 없는 파일과 설치 폴더 최상위 `config.json` 은 항상 유지합니다. `/keepdata=no` 는 보호된 실행 폴더의 `config.json`, `system-dns-backup.json`, `service.log`, `9ns.log` 및 확인된 이전 로그만 삭제합니다. 비어 있지 않은 폴더는 유지하며 외부 휴대용 사본은 중지 대상에서 제외합니다.

DNS 복원이나 드라이버 제거 경고가 발생하면 로그를 확인하세요. 파일 삭제 실패 시 재시도를 위해 ARP 항목이 남습니다.

제거 프로그램 종료 코드:

| 코드 | 기능 |
| --- | --- |
| `0` | 성공 |
| `1` | 작업 또는 로그의 치명적 오류 |
| `2` | 잘못된 인수 |
| `3` | 사전 검사 실패 |
| `4` | 경고 발생. 로그와 완료 보고서를 확인하세요. |
| `1602` | 취소됨 |

`uninstall.bat` 는 `uninstall.exe` 가 없을 때만 사용하는 비상 수단입니다. DNS를 복원하지 않으며 정리와 기록 범위가 제한적입니다. 실행 파일이 있을 때 `9ns.exe --restore-dns` 를 먼저 실행한 뒤 관리자 권한으로 스크립트를 실행하세요. 서비스 명령의 `--quiet` 옵션은 모달 대화 상자를 숨깁니다.

## 복구

등록 폴더에서 `uninstall.exe /repair` 또는 `uninstall.exe /repair /silent` 를 실행하세요. 설치된 프로세스를 중지하고 어댑터 DNS를 복원합니다. 복구 매니페스트와 제거 프로그램을 저장한 뒤 포함된 파일을 다시 풉니다.

`%ProgramData%\9NS` 설정, 알 수 없는 파일 및 현재 버전을 유지합니다. `/service=yes` 와 `/driver=yes` 는 선택한 항목을 재등록하며 나머지도 유지됩니다. 설치 로그와 종료 코드가 적용됩니다. 기본 복구는 명령줄에서 실행하며 Windows에 MSI 복구 버튼은 표시되지 않습니다.

## 기본 설치 프로그램 빌드

MSYS2 UCRT64 셸에서 먼저 휴대용 패키지를 빌드한 다음 다음을 실행하세요:

```bash
python scripts/package_windows.py
python scripts/create_setup.py
```

생성기는 기존 휴대용 ZIP을 재사용하므로 앱 변경 후에는 ZIP을 다시 만드세요. 이 마법사와 명령줄 옵션은 기본 설치 프로그램에 적용되며, 별도의 선택적 Inno Setup 스크립트에는 적용되지 않습니다.
