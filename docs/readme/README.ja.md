<div align="center">

<img src="../../src/resources/9ns-mark.svg" alt="9NS" width="128" height="128">

# 9NS

**Windows 向けの高機能なシステム DNS クライアント**

[English](../../README.md) · [العربية](README.ar.md) · [Deutsch](README.de.md) · [Español](README.es.md) · [فارسی](README.fa.md) · [Français](README.fr.md) · [हिन्दी](README.hi.md) · [Հայերեն](README.hy.md) · **日本語** · [한국어](README.ko.md) · [Bahasa Melayu](README.ms.md) · [Русский](README.ru.md) · [Türkçe](README.tr.md) · [简体中文](README.zh_CN.md)

</div>

## 概要

**9NS** は Windows 10 および 11（x64）用の DNS クライアント、プロキシ、ルーティングエンジンです。ローカルのポート 53 でシステムの DNS 問い合わせを受け付け、フィルター規則と通信設定に従って上流サーバーやサーバープールに転送します。

インストール、アップグレード、無人セットアップ、修復、削除の手順は [install.md](../install/install.ja.md) をご覧ください。

## 主な機能

- DoH、DoT、DoQ、DNSCrypt、ODoH による暗号化通信のほか、平文の DNS も利用できます。
- 上流サーバーとプールの選択には、フェイルオーバー、最速サーバー、ラウンドロビン、ランダムの各方式を使えます。
- ドメインのパターンや問い合わせの種類に応じて転送や遮断ができます。hosts ファイルとブロックリストの取り込みにも対応しています。
- DNSSEC で応答を検証し、安全、未保護、不正、判定不能の各状態を表示します。
- IPv4 と IPv6 のループバックに対応し、複数のインターフェイスを使う環境で DNS 漏えいを抑えます。異常終了時には監視プロセスがアダプターの DNS 設定を復元できます。
- 問い合わせ履歴をリアルタイムで検索、絞り込みし、生のパケット、デコード結果、応答時間を確認できます。
- 公開リゾルバーとリレーを検索、並べ替え、絞り込みし、遅延を比較できます。取り込んだリストは、次にウェブから更新するまで現在の一覧に代わって表示されます。
- 必要に応じて Windows のバックグラウンドサービス、カーネルの DNS 保護ドライバー、ループバック専用の SOCKS/HTTP CONNECT 転送プロキシを利用できます。

プロトコル、画面の操作、リストの取り込み、プロキシの制限については [features.md](../features/features.md) をご覧ください。

## 動作要件

- Windows 10 または 11（x64）。
- ローカル DNS とアダプターの設定を管理するための管理者権限。
- オプションのカーネルドライバーには Windows Driver Kit と、信頼された署名証明書またはテスト署名の設定が必要です。

## ビルド

CMake、Ninja、Qt 6.12.1、GCC 16.2.x、C++26、OpenSSL、libsodium、nlohmann-json を用意し、MSYS2 UCRT64 シェルでプロジェクトのルートから次のコマンドを実行します。

```bash
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR="$(cygpath -m "$MSYSTEM_PREFIX")"
cmake --build build-win
```

Linux では [scripts/setup-mxe-cross.sh](../../scripts/setup-mxe-cross.sh) が MXE で Qt の依存関係を構築し、アプリとテストを Windows 向けにクロスコンパイルして Wine 上で CTest を実行します。ビルド、テスト、パッケージ作成の詳細は [CONTRIBUTING.md](../../CONTRIBUTING.md) をご覧ください。

## 設定

設定の保存先は `%ProgramData%\9NS\config.json` です。プロキシの任意設定を含む完全な例は [src/config/config.example.json](../../src/config/config.example.json) にあります。

初回起動ウィザードは設定を保存してから、DNS エンジンを開始するか確認します。リストの末尾には編集可能な既定のルールが追加されます。DNS 設定では、手動テストに使うホスト名と、同時にテストするサーバー数を変更できます。

リゾルバーブラウザーは [DNSCrypt](https://github.com/DNSCrypt/dnscrypt-resolvers) 公式の公開リゾルバーとリレーのリポジトリに同期します。8 MiB までの Markdown（`.md` または `.markdown`）、CSV、TXT を取り込めます。各レコードには有効な `sdns://` スタンプが必要です。

## インストールとアンインストール

ウィザードとコマンドラインのどちらでも、インストール、更新、修復、削除ができます。前提条件、コマンドのオプション、データの保持、復旧方法は [install.md](../install/install.ja.md) をご覧ください。

## 寄付

9NS は無料のオープンソースソフトウェアです。ビットコインの寄付で保守を支援できます。

**BTC (Native SegWit / bech32)**

```
bc1qe0fg8qsc6n7ffke22qz38727e0nxnersq0en2u
```

同じアドレスはアプリの **9NS について** と、公開リゾルバーブラウザーの **寄付** ボタンからも確認できます。

---

## ライセンス

9NS は GNU Affero General Public License v3.0 の下で配布されています。詳細は [LICENSE](../../LICENSE) をご覧ください。
