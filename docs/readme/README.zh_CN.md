<div align="center">

<img src="../../src/resources/9ns-mark.svg" alt="9NS" width="128" height="128">

# 9NS

**适用于 Windows 的高级系统 DNS 客户端**

[English](../../README.md) · [العربية](README.ar.md) · [Deutsch](README.de.md) · [Español](README.es.md) · [فارسی](README.fa.md) · [Français](README.fr.md) · [हिन्दी](README.hi.md) · [Հայերեն](README.hy.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [Bahasa Melayu](README.ms.md) · [Русский](README.ru.md) · [Türkçe](README.tr.md) · **简体中文**

</div>

## 概述

**9NS** 是适用于 Windows 10 和 11（x64）的 DNS 客户端、代理和路由引擎。它在本地 53 端口接收系统 DNS 请求，根据过滤规则和传输设置，将请求转发到指定的上游服务器或服务器池。

安装、升级、无人值守安装、修复及卸载步骤请参阅 [install.md](../install/install.zh_CN.md)。

## 功能

- 支持 DoH、DoT、DoQ、DNSCrypt 和 ODoH 加密传输，也支持明文 DNS。
- 可为上游服务器和服务器池选择故障转移、最快响应、轮询或随机策略。
- 根据域名模式和查询类型转发或拦截请求。支持导入 hosts 文件和拦截列表。
- 使用 DNSSEC 验证上游响应，区分安全、不安全、无效和无法确定四种状态。
- 支持 IPv4 和 IPv6 双栈回环接口，减少多网卡环境下的 DNS 泄漏。程序意外退出后，监控进程可恢复网卡的 DNS 设置。
- 实时查看、搜索和筛选查询记录，检查原始数据包、解码结果和响应延迟。
- 搜索、排序和筛选公共解析器及中继，测试响应延迟。导入的列表会替换当前显示的目录，直到下次从网络刷新。
- 可选用 Windows 后台服务、内核级 DNS 防护驱动程序，或仅监听回环接口的 SOCKS/HTTP CONNECT 转发代理。

有关协议、界面工具、列表导入和代理限制的详细信息，请参阅 [features.md](../features/features.md)。

## 系统要求

- Windows 10 或 11（x64）。
- 需要管理员权限来管理本地 DNS 和网络适配器设置。
- 可选的内核驱动程序需要 Windows Driver Kit，以及受信任的签名证书或测试签名配置。

## 构建

安装 CMake、Ninja、Qt 6.12.1、GCC 16.2.x、C++26、OpenSSL、libsodium 和 nlohmann-json 后，在 MSYS2 UCRT64 终端中进入项目根目录并运行以下命令。

```bash
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR="$(cygpath -m "$MSYSTEM_PREFIX")"
cmake --build build-win
```

在 Linux 上，[scripts/setup-mxe-cross.sh](../../scripts/setup-mxe-cross.sh) 使用 MXE 构建 Qt 依赖，交叉编译 Windows 应用程序和测试，并通过 Wine 运行 CTest。构建、测试和打包说明见 [CONTRIBUTING.md](../../CONTRIBUTING.md)。

## 配置

配置保存在 `%ProgramData%\9NS\config.json`。包含可选代理设置的完整示例见 [src/config/config.example.json](../../src/config/config.example.json)。

首次启动向导会先保存配置，再询问是否启动 DNS 引擎。向导会在列表末尾添加一条可编辑的默认规则。可在 DNS 设置中指定手动测试使用的主机名，以及同时检测的服务器数量。

解析器浏览器与 [DNSCrypt](https://github.com/DNSCrypt/dnscrypt-resolvers) 官方公共解析器及中继仓库同步。支持导入最大为 8 MiB 的 Markdown（`.md` 或 `.markdown`）、CSV 和 TXT 文件。每条记录必须包含有效的 `sdns://` 标记。

## 安装与卸载

图形向导和命令行安装程序均支持安装、升级、修复和卸载。有关先决条件、命令行选项、数据保留和恢复步骤，请参阅 [install.md](../install/install.zh_CN.md)。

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
