# 安装、升级、修复和卸载

[English](install.md) · [العربية](install.ar.md) · [Deutsch](install.de.md) · [Español](install.es.md) · [فارسی](install.fa.md) · [Français](install.fr.md) · [हिन्दी](install.hi.md) · [Հայերեն](install.hy.md) · [日本語](install.ja.md) · [한국어](install.ko.md) · [Bahasa Melayu](install.ms.md) · [Русский](install.ru.md) · [Türkçe](install.tr.md) · **简体中文**

[9NS · README](../readme/README.zh_CN.md)

本指南涵盖面向所有 Windows 用户的原生安装程序 `9NS-Setup-1.5.5.exe`、MSI 包 `9NS-Setup-1.5.5.msi`、便携归档 `9ns-windows-x64.zip`、原生 Linux 包 `9ns_1.5.5_amd64.deb`、`9ns-1.5.5.x86_64.rpm` 以及 AppImage。Windows 向导和命令行选项与可选的 Inno Setup 脚本相互独立。

## Linux 软件包

Debian 和 RPM 软件包安装相同的内容：

| 路径 | 用途 |
| --- | --- |
| `/usr/bin/9ns` | Qt 桌面应用，以普通用户运行。 |
| `/usr/libexec/9ns/9nsd` | `9ns.service` 使用的无界面解析器。 |
| `/usr/libexec/9ns/9ns-dns` | 由 `9ns-dns.service` 驱动的可选主机 DNS 覆盖辅助程序。 |
| `/usr/lib/systemd/system/9ns.service` | 系统解析器单元。 |
| `/usr/lib/systemd/system/9ns-dns.service` | 可选启用的单元，用于将主机 DNS 指向解析器。 |
| `/usr/share/9ns/config.json` | 服务配置文件示例。 |
| `/usr/share/applications/9ns.desktop`、`/usr/share/icons/hicolor/scalable/apps/9ns.svg` | 桌面项和图标。 |
| `/usr/share/doc/9ns/copyright` | AGPL-3.0 许可证文本。 |

使用 `sudo apt install ./9ns_1.5.5_amd64.deb` 或 `sudo dnf install ./9ns-1.5.5.x86_64.rpm` 安装。安装过程不会启用或启动任何单元，也不会触碰 `/etc/resolv.conf`。

### 配置并启动系统服务

```bash
sudo install -d -m 0700 /etc/9ns
sudo install -o root -g root -m 0600 /usr/share/9ns/config.json /etc/9ns/config.json
sudo systemctl enable --now 9ns.service
systemctl status 9ns.service
```

服务以带有 `CAP_NET_BIND_SERVICE` 的动态非特权用户运行，通过 systemd 凭据读取配置文件，并向 systemd 报告就绪状态。缺少 `/etc/9ns/config.json` 时拒绝启动。可在不启动任何内容的情况下使用 `/usr/libexec/9ns/9nsd --check /etc/9ns/config.json` 验证配置文件。

桌面应用会将自己的预览配置写入 `~/.config/9ns/config.json` 并监听 1053 端口，因此不会与服务冲突。只有服务配置中的 `system_dns: true` 才会请求系统路由。

### 可选的主机 DNS

`9ns-dns.service` 默认禁用。要将主机 DNS 路由到 9NS：

```bash
sudo systemctl enable --now 9ns-dns.service
```

它会写入 `/etc/9ns/dns-override.conf`，并拒绝触碰并非由自己创建的文件。停止它即可恢复之前的解析器行为。

### 升级与移除

```bash
sudo apt install ./9ns_1.5.5_amd64.deb   # 或: sudo dnf upgrade -y ./9ns-1.5.5.x86_64.rpm
sudo apt remove 9ns                        # 或: sudo dnf remove 9ns
```

升级会在替换辅助程序前停止服务，并将其保持在停止状态以便检查。移除会停止两个单元、删除覆盖配置，并保留 `/etc/9ns/` 和桌面应用的 `~/.config/9ns/` 不变。

### 其他 Linux 制品

对于没有匹配 DEB/RPM 的发行版，还发布 AppImage（`9ns-1.5.5-x86_64.AppImage`）。将其标记为可执行并直接运行；它不会注册到 systemd。Windows 便携归档 `9ns-windows-x64.zip` 是供安装生成器和手动部署使用的构建产物；日常使用请优先选择原生安装程序。

## Windows 安装程序

发布两个原生包：`9NS-Setup-1.5.5.exe`（下文所述的向导和命令行安装程序）和 `9NS-Setup-1.5.5.msi`（用于企业部署的 MSI 封装）。MSI 暴露 `INSTALLSERVICE` 和 `INSTALLDRIVER` 属性，并遵循与 EXE 相同的组件默认值。交互式安装请优先使用 EXE；当部署工具要求 MSI 时使用 MSI。

## 系统要求

- Windows 10 或 11（x64）。
- 需要管理员权限，安装程序会请求提升权限。
- 可选的内核 DNS 防护驱动必须符合 Windows 驱动签名要求。只有了解并接受安全风险后才能启用测试签名。

安装前会检查 Windows 版本与 x64 兼容性、系统自带的 `tar.exe`、目标目录和权限、可用磁盘空间以及正在运行的 9NS 进程和服务。

## 安装

1. 运行 `9NS-Setup-1.5.5.exe` 并阅读许可协议。
2. 选择 **Typical** 使用默认设置，或选择 **Custom** 指定目录和组件。
3. 确认选择并等待安装完成。只有勾选启动选项并单击 **Finish** 时才会启动应用。

首次安装默认创建桌面和开始菜单快捷方式。后台服务和内核 DNS 防护驱动默认不选。安装驱动需要兼容的签名驱动或正确配置的测试机。

应用内的首次启动向导独立于安装程序。在应用中选择 **Finish** 保存配置，然后决定是否启动 DNS 引擎。取消不会修改配置文件。如果从旧安装保留了有效配置但没有完成标记，替换前应用会要求确认。

### 升级现有安装

升级前，从托盘菜单退出 9NS，正常停止后台服务，以便恢复网卡 DNS。重新安装驱动前先停止 `NineNsFlt`。常规安装不会强制结束应用或服务进程。

已注册的安装会就地升级。`%ProgramData%\9NS` 下的设置和 DNS 备份以及安装根目录的 `config.json` 均会保留。取消勾选不会移除已安装的组件。更新服务程序路径会保留服务账户、启动和恢复设置。新注册的服务在下次 Windows 启动时运行。

### 安装失败与恢复

替换文件前，安装程序会在恢复清单中记录计划管理的文件。即使尚未复制 `9ns.exe`，也能通过清单重试。未知文件会保留，新出现的非托管文件也不会被覆盖。

安装失败时**不会自动回滚**，部分文件可能已更新。解决报错后重新运行安装程序，请保留恢复清单。新建服务安装失败时，程序会请求回滚，并报告是否已请求删除或最终状态是否未知。Windows 可能等到服务停止且句柄全部关闭后才实际删除服务。

安装程序不会启动后台服务、重启 Windows、启用测试签名或关闭安全启动。

## 无人值守安装和命令行选项

以管理员身份打开 PowerShell。使用 `/silent` 安装时必须提供 `/acceptlicense`。静默模式不会绕过 UAC，即使指定 `/launch=yes` 也不会启动应用。

```powershell
$setup = Start-Process -FilePath .\9NS-Setup-1.5.5.exe -ArgumentList @(
    '/silent', '/acceptlicense', '/service=yes', '/driver=no',
    '/desktop=no', '/startmenu=yes'
) -Wait -PassThru
$setup.ExitCode
```

选项不区分大小写，每个选项只能使用一次。

| 选项 | 说明 |
| --- | --- |
| `/silent` | 隐藏界面。安装时还需 `/acceptlicense`。 |
| `/uninstall` | 移除已注册的原生安装。 |
| `/repair` | 重新解压内置文件以修复已注册的安装。 |
| `/keepdata=yes\|no` | 卸载时保留数据。 (默认值 `yes`) |
| `/acceptlicense` | 接受随附的 AGPL v3 许可协议。 |
| `/dir=<absolute folder>` | 使用已注册目录，新安装默认使用 `Program Files\9NS`。 |
| `/log=<absolute file>` | 创建新的 UTF-8 日志。父目录必须已存在，不能覆盖已有文件。 |
| `/desktop=yes\|no` | 创建桌面快捷方式。 (默认值 `yes`) |
| `/startmenu=yes\|no` | 创建开始菜单快捷方式。 (默认值 `yes`) |
| `/service=yes\|no` | 注册后台服务。 (默认值 `no`) |
| `/driver=yes\|no` | 安装内核 DNS 防护驱动。 (默认值 `no`) |
| `/launch=yes\|no` | 完成后启动应用。静默模式始终禁用。 (默认值 `yes`) |
| `/help` 或 `/?` | 显示帮助。`/silent /help` 直接输出帮助，不显示对话框。 |

包含空格的参数需整体加引号，例如 `"/dir=C:\Program Files\9NS"`。

默认日志 `%TEMP%\9NS-Setup-<random>.log` 使用唯一文件名，记录安装阶段、预检错误和组件警告。完成页面和控制台会显示其路径。

安装程序退出代码：

| 代码 | 说明 |
| --- | --- |
| `0` | 成功 |
| `1` | 安装或日志写入失败 |
| `2` | 命令行无效 |
| `3` | 安装预检失败 |
| `4` | 核心文件已安装，但组件或日志有警告。请检查日志，此代码不能确认服务或驱动安装成功。 |
| `1602` | 已取消 |

`/uninstall` 不能和 `/repair` 或安装组件选项同时使用。`/dir` 必须与注册目录一致。静默卸载无需 `/acceptlicense`。

## 卸载

在 Windows 的**已安装的应用**或**添加或删除程序**中选择 **9NS** → **卸载**，也可从注册目录运行 `uninstall.exe /uninstall`。卸载程序会请求管理员权限，默认保留设置、日志和 DNS 备份。

卸载要求存在安装注册信息和有效的文件归属清单。清单缺失或无法读取时，预检会失败，不会递归删除安装目录。

以下示例静默卸载并删除支持清理的运行数据。

```powershell
$remove = Start-Process -FilePath '.\uninstall.exe' -ArgumentList @(
    '/uninstall', '/silent', '/keepdata=no', '/log=C:\temp\9ns-uninstall.log'
) -Wait -PassThru
$remove.ExitCode
```

日志父目录必须已存在，日志文件必须尚不存在。Windows 静默卸载默认保留数据。

卸载程序关闭已安装的界面，停止并删除服务，等待监控进程退出，在移除应用文件前执行 `9ns.exe --restore-dns`。随后清理驱动服务、已识别的驱动包、共享快捷方式、当前用户的 `HKCU\Software\9NS`、清单内的文件和空目录。只有文件删除成功才会移除系统程序列表中的 ARP 条目。运行中的 `uninstall.exe` 可能需要重启后才能删除，完成报告和日志会说明情况。

未知文件和安装根目录下的 `config.json` 始终保留。`/keepdata=no` 仅删除受保护运行目录中的 `config.json`, `system-dns-backup.json`, `service.log`, `9ns.log` 和已识别的轮转日志。非空目录会保留。卸载程序不会主动停止注册目录外的便携版。

恢复 DNS 或移除驱动失败会产生警告。请查看日志确认网卡 DNS 和驱动状态。文件删除失败时会保留 ARP 条目以便重试。

卸载程序退出代码：

| 代码 | 说明 |
| --- | --- |
| `0` | 成功 |
| `1` | 操作或日志出现严重错误 |
| `2` | 参数无效 |
| `3` | 预检失败 |
| `4` | 有警告，请查看日志和完成报告。 |
| `1602` | 已取消 |

只有缺少 `uninstall.exe` 时才应紧急使用 `uninstall.bat`。它不能恢复网卡 DNS，也不提供同等的清理和日志保障。请趁程序仍可用时先运行 `9ns.exe --restore-dns`，再以管理员权限运行脚本。服务命令支持 `--quiet` 来隐藏模态对话框。

## 修复

在注册目录中运行 `uninstall.exe /repair` 或 `uninstall.exe /repair /silent`。修复会停止已安装的进程，恢复网卡 DNS，并重新解压内置应用文件。程序先写入恢复清单和卸载程序，再替换文件。

修复保留 `%ProgramData%\9NS` 中的设置和未知文件，不恢复出厂设置，也不升级版本。`/service=yes` 和 `/driver=yes` 会重新注册所选组件，未选组件不会被移除。日志和退出代码与安装程序一致。原生非 MSI 版本通过命令行修复，不在 Windows 中提供修复按钮。

## 构建原生安装程序

在 MSYS2 UCRT64 终端中先构建便携包，再运行：

```bash
python scripts/package_windows.py
python scripts/create_setup.py
```

生成器会复用现有的便携版 ZIP，修改应用后请重新构建 ZIP。上述向导和命令行选项适用于原生安装程序，不适用于单独的可选 Inno Setup 脚本。
