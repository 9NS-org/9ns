<div align="center">

<img src="../../src/resources/9ns-mark.svg" alt="9NS" width="128" height="128">

# 9NS

**适用于 Windows 和 Linux 的高级系统 DNS 客户端**

[English](../../README.md) · [العربية](README.ar.md) · [Deutsch](README.de.md) · [Español](README.es.md) · [فارسی](README.fa.md) · [Français](README.fr.md) · [हिन्दी](README.hi.md) · [Հայերեն](README.hy.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [Bahasa Melayu](README.ms.md) · [Русский](README.ru.md) · [Türkçe](README.tr.md) · **简体中文**

</div>

<div align="center">
  <img src="../Main.png" alt="9NS 主窗口，显示 Logs、DNS、Settings 侧边栏和 DNS Servers 表格" width="900">
</div>

## 概述

**9NS** 是适用于 Windows 10 和 11（x64）以及 Linux（x86_64）的 DNS 客户端、代理和路由引擎。它在本地 53 端口接收系统 DNS 请求，并通过可配置的上游、加密传输、服务器池和过滤规则进行转发。

安装、升级、无人值守安装、修复及卸载步骤请参阅 [install.md](../install/install.zh_CN.md)。

## 功能

- **加密 DNS：** DNS over HTTPS (DoH)、DoH over HTTP/3（DoH3 类型可保存但尚未实现）、DNS over TLS (DoT)、DNS over QUIC (DoQ)、DNSCrypt 和 Oblivious DoH (ODoH)；也支持明文 DNS。
- **解析器选择：** 可为上游服务器和服务器池配置故障转移、最快响应、轮询或随机策略。按上游设置的 EDNS 选项涵盖负载大小、客户端子网前缀、NSID、Cookie 和自定义选项。
- **规则与过滤：** 根据域名模式和查询类型转发或拦截请求。支持导入 hosts 文件和拦截列表。
- **DNSSEC：** 验证安全的上游响应，并报告安全、不安全、伪造或无法确定的结果。
- **隐私保护：** 双栈回环、多网卡环境下的泄漏缓解，以及可在意外退出后恢复网卡 DNS 的看门狗。可选的 DNS 策略可拦截注入的 DNS、阻止系统 TCP DNS，并在强制门户登录期间旁路本地 DNS。
- **查询工具：** 浏览实时查询记录，检查解码后的数据包和原始数据包，搜索和筛选结果，并查看响应延迟。
- **解析器浏览器：** 搜索公共解析器和中继，测试响应延迟，排序和筛选条目，并导入 Markdown、CSV 或 TXT 列表。导入的列表会替换当前显示的目录，直到下次从网络刷新。
- **可选集成：** 运行 Windows 后台服务或 Linux systemd 解析器，启用内核级 DNS 守护驱动，或提供仅监听回环的 SOCKS/HTTP CONNECT 转发代理。
- **[Personal DNS Servers](../dnsserver/SERVER.md):** 通过 SSH 部署和管理 Linux DNS 解析器。
- **DNS Checker:** 在 9NS 引擎运行时输入网址或主机名。可将应答导出为 CSV。PTR 查询使用 A 和 AAAA 应答返回的地址。

有关协议、界面工具、列表导入和代理限制的详细信息，请参阅 [features.md](../features/features.zh_CN.md)。

## 系统要求

### Windows

- Windows 10 或 11（x64）。
- 需要管理员权限来管理本地 DNS 和网络适配器设置。
- 可选的内核驱动程序需要 Windows Driver Kit，以及受信任的签名证书或测试签名配置。

### Linux

- 带 systemd 的 x86_64 发行版（Debian、Ubuntu、Fedora 和 RHEL 为受支持的目标）。
- Qt 6.12.1、含 QUIC 和 HPKE 的 OpenSSL 3、libsodium、libcurl 和 libsystemd。
- 以管理员权限在 53 端口运行随附的 `9ns.service`。桌面应用以普通用户运行，并在 1053 端口预览。

## 构建

在 MSYS2 UCRT64 终端中安装 CMake、Ninja、Qt 6.12.1、GCC 16.2.x、C++26、OpenSSL、libsodium、libssh 和 nlohmann-json 后构建：

```bash
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR="$(cygpath -m "$MSYSTEM_PREFIX")"
cmake --build build-win
```

在 Linux 上，使用相同的固定工具链通过 CMake 和 Ninja 原生构建：

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

使用 `-DNS9_FORMAT=DEB` 或 `-DNS9_FORMAT=RPM` 配合 `cpack` 可构建 `9ns_1.5.7_amd64.deb` 或 `9ns-1.5.7.x86_64.rpm`。完整的工具链固定和打包规则见 [CONTRIBUTING.md](../../CONTRIBUTING.md)。

在 Linux 上，原生构建不再需要 [`scripts/setup-mxe-cross.sh`](../../scripts/setup-mxe-cross.sh)；仅在从 Linux 交叉构建 Windows 程序时保留。构建、测试和打包说明见 [CONTRIBUTING.md](../../CONTRIBUTING.md)。

## 配置

在 Windows 上，应用配置保存在 `%ProgramData%\9NS\config.json`。在 Linux 上，服务配置文件为 `/etc/9ns/config.json`，桌面预览配置为 `~/.config/9ns/config.json`。包含可选代理设置的完整示例见 [src/config/config.example.json](../../src/config/config.example.json)。

### 首次启动与 DNS 设置

完成首次启动向导后，会在 `config.json` 中保存 `"First start wizard": true`。取消不会修改文件，向导会在下次启动时再次出现。如果已有配置但没有该标记，替换前 9NS 会先询问。保存与启动引擎是两个独立选项。向导会添加一条可编辑的**默认**规则，初始匹配全部（`*`）并使用当前默认服务器或服务器池。该规则始终位于末尾，无法在规则界面中删除；新规则会插入其上方。

在 **设置 → DNS → 验证与诊断** 中，**测试主机名**（`test_hostname`）默认为 `example.com`。被测服务器会收到该名称，请使用公开主机名。**并发服务器检查**（`concurrent_server_checks`）默认为 10（范围 1–64）。在公共解析器浏览器中，超出该上限的检查会等待空闲槽位。请在新的手动测试前保存；这些设置不影响自动的“最快池”检查。

**DNS 防护** 组包含四项可选设置（默认均为 `false`）：

- `clear_dns_cache_on_change` 会在保存、导入或重新加载已更改的配置后，清除正在运行的桌面解析器的应答缓存，并尝试清除 Windows DNS 客户端缓存。草稿编辑、写入失败以及未产生变化的保存都不会清除任何缓存。Windows 服务有自己的缓存，并在重启时读取已保存的设置。
- `intercept_injected_dns` 强制 UDP 53 经由 9NS，使第三方过滤器无法向远程解析器注入 DNS。由可选的 NineNsFlt 内核 DNS 守护驱动强制执行。
- `block_system_dns_tcp` 阻止系统解析器向非回环目标发送明文 DNS over TCP。回环仍允许。同样由 NineNsFlt 驱动强制执行。
- `captive_portal_and_local_bypass` 检测强制门户，并在每个门户会话最长五分钟内将本地名称（以及门户登录流量）路由到适配器的 DNS。

**设置 → 通用 → 查询日志** 保存按用户的显示首选项（显示/隐藏查询日志以及默认状态筛选）。它们保存在用户设置中，不在 `config.json` 里。

解析器浏览器与官方 [DNSCrypt 公共解析器及中继仓库](https://github.com/DNSCrypt/dnscrypt-resolvers) 同步。用户导入支持 Markdown（`.md`/`.markdown`）、CSV 和 TXT 文件，最大 8 MiB；每条记录必须包含有效的 `sdns://` 标记。

## 安装与卸载

在 Windows 上，原生安装向导（`9NS-Setup-1.5.7.exe`）和 MSI 包（`9NS-Setup-1.5.7.msi`）支持安装、升级、修复和卸载。此外还发布便携 ZIP（`9ns-windows-x64.zip`）。

在 Linux 上，使用 `sudo apt install ./9ns_1.5.7_amd64.deb` 或 `sudo dnf install ./9ns-1.5.7.x86_64.rpm` 安装发行版软件包。该包提供桌面应用（`/usr/bin/9ns`）、无界面解析器（`/usr/libexec/9ns/9nsd`）和两个 systemd 单元。安装时不会启用或启动任何单元：请从 `/usr/share/9ns/config.json` 示例创建 `/etc/9ns/config.json`，然后执行 `sudo systemctl enable --now 9ns.service`。单独的 `9ns-dns.service` 为可选启用，用于将主机 DNS 指向该解析器。

有关先决条件、命令行选项、数据保留和恢复步骤，请参阅 [install.md](../install/install.zh_CN.md)。

## 捐赠

9NS 是免费的开源软件。您可以捐赠比特币来支持项目维护。

**BTC (Native SegWit / bech32)**

```
bc1qe0fg8qsc6n7ffke22qz38727e0nxnersq0en2u
```

您也可以在应用的“关于 9NS”中或通过公共解析器浏览器中的“捐赠”按钮查看此地址。

---

## 许可证

9NS 采用 GNU Affero General Public License v3.0 许可证。详情请参阅 [LICENSE](../../LICENSE)。
