<div align="center">

<img src="../../src/resources/9ns-mark.svg" alt="9NS" width="128" height="128">

# 9NS

**Windows および Linux 向けの高機能なシステム DNS クライアント**

[English](../../README.md) · [العربية](README.ar.md) · [Deutsch](README.de.md) · [Español](README.es.md) · [فارسی](README.fa.md) · [Français](README.fr.md) · [हिन्दी](README.hi.md) · [Հայերեն](README.hy.md) · **日本語** · [한국어](README.ko.md) · [Bahasa Melayu](README.ms.md) · [Русский](README.ru.md) · [Türkçe](README.tr.md) · [简体中文](README.zh_CN.md)

</div>

<div align="center">
  <img src="../Main.png" alt="Logs、DNS、Settings のサイドバーと DNS Servers テーブルを表示した 9NS のメインウィンドウ" width="900">
</div>

## 概要

**9NS** は Windows 10 および 11（x64）と Linux（x86_64）向けの DNS クライアント、プロキシ、ルーティングエンジンです。ローカルのポート 53 でシステムの DNS 問い合わせを受け付け、設定可能な上流サーバー、暗号化トランスポート、サーバープール、フィルター規則を通じて転送します。

インストール、アップグレード、無人セットアップ、修復、削除の手順は [install.md](../install/install.ja.md) をご覧ください。

## 主な機能

- **暗号化 DNS:** DNS over HTTPS (DoH)、DoH over HTTP/3（DoH3 型は保存されますが未実装です）、DNS over TLS (DoT)、DNS over QUIC (DoQ)、DNSCrypt、Oblivious DoH (ODoH)。平文の DNS も利用できます。
- **リゾルバーの選択:** フェイルオーバー、最速サーバー、ラウンドロビン、ランダムの各方式で上流サーバーとプールを設定できます。上流ごとの EDNS オプションではペイロードサイズ、クライアントサブネット接頭辞、NSID、Cookie、カスタムオプションを指定できます。
- **ルールとフィルタリング:** ドメインのパターンや問い合わせの種類に応じて転送や遮断ができます。hosts ファイルとブロックリストの取り込みにも対応しています。
- **DNSSEC:** セキュアな上流応答を検証し、安全、未保護、不正、判定不能の各状態を報告します。
- **プライバシー保護:** デュアルスタックのループバック、マルチホーム環境での漏えい対策、異常終了後にアダプターの DNS を復元できる監視機能。任意の DNS ポリシー制御では、注入された DNS の傍受、システムからの TCP DNS の遮断、キャプティブポータル認証中のローカル DNS バイパスができます。
- **クエリツール:** ライブの問い合わせ履歴を閲覧し、デコード済みと生のパケット詳細を検査し、結果を検索・絞り込みし、応答時間を確認できます。
- **リゾルバーブラウザー:** 公開リゾルバーとリレーを検索し、遅延を測定し、並べ替え・絞り込みし、Markdown、CSV、TXT の一覧を取り込めます。取り込んだ一覧は、次にウェブから更新するまで現在のカタログに代わって表示されます。
- **任意の連携:** Windows のバックグラウンドサービスまたは Linux の systemd リゾルバーを実行し、カーネルの DNS ガードドライバーを有効にし、ループバック専用の SOCKS/HTTP CONNECT 転送プロキシを提供できます。
- **[Personal DNS Servers](../dnsserver/SERVER.md):** SSH 経由で Linux リゾルバーを導入・管理します。
- **DNS Checker:** 9NS エンジンの実行中に URL またはホスト名を入力します。応答は CSV に出力できます。PTR 検索には A と AAAA の応答で得たアドレスを使います。

プロトコル、画面の操作、リストの取り込み、プロキシの制限については [features.md](../features/features.ja.md) をご覧ください。

## 動作要件

### Windows

- Windows 10 または 11（x64）。
- ローカル DNS とアダプターの設定を管理するための管理者権限。
- オプションのカーネルドライバーには Windows Driver Kit と、信頼された署名証明書またはテスト署名の設定が必要です。

### Linux

- systemd を備えた x86_64 ディストリビューション（Debian、Ubuntu、Fedora、RHEL が対象）。
- Qt 6.12.1、QUIC と HPKE 対応の OpenSSL 3、libsodium、libcurl、libsystemd。
- ポート 53 で同梱の `9ns.service` を実行するための管理者権限。デスクトップアプリは通常ユーザーとして実行され、ポート 1053 でプレビューします。

## ビルド

MSYS2 UCRT64 シェルで CMake、Ninja、Qt 6.12.1、GCC 16.2.x、C++26、OpenSSL、libsodium、libssh、nlohmann-json を用意してビルドします。

```bash
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR="$(cygpath -m "$MSYSTEM_PREFIX")"
cmake --build build-win
```

Linux では、同じ固定ツールチェーンを使って CMake、Ninja でネイティブにビルドします。

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

`-DNS9_FORMAT=DEB` または `-DNS9_FORMAT=RPM` と `cpack` で `9ns_1.5.7_amd64.deb` または `9ns-1.5.7.x86_64.rpm` を作成します。ツールチェーンの固定とパッケージ作成の完全な手順は [CONTRIBUTING.md](../../CONTRIBUTING.md) をご覧ください。

Linux ではネイティブビルドに [`scripts/setup-mxe-cross.sh`](../../scripts/setup-mxe-cross.sh) は不要になりました。Linux から Windows バイナリをクロスビルドする場合にのみ残しています。ビルド、テスト、パッケージ作成の詳細は [CONTRIBUTING.md](../../CONTRIBUTING.md) をご覧ください。

## 設定

Windows ではアプリの設定は `%ProgramData%\9NS\config.json` に保存されます。Linux ではサービス用プロファイルが `/etc/9ns/config.json`、デスクトップのプレビューが `~/.config/9ns/config.json` です。プロキシの任意設定を含む完全な例は [src/config/config.example.json](../../src/config/config.example.json) にあります。

### 初回起動と DNS 設定

初回起動ウィザードを完了すると、`config.json` に `"First start wizard": true` が保存されます。キャンセルするとファイルは変更されず、次回起動時にウィザードが再表示されます。このマーカーのない既存の設定がある場合は、置き換える前に 9NS が確認を求めます。保存とエンジンの開始は別の選択です。ウィザードは編集可能な **既定** ルールを追加します。これは最初はすべて一致 (`*`) で、現在の既定サーバーまたはプールを使います。ルール画面では末尾に残り、削除できません。新しいルールはその上に追加されます。

**設定 → DNS → 検証と診断** では、**テストホスト名** (`test_hostname`) の既定値が `example.com` です。テスト対象のサーバーにはこの名前が送られるため、公開ホスト名を指定してください。**同時サーバーチェック** (`concurrent_server_checks`) の既定値は 10（範囲 1～64）です。公開リゾルバーブラウザーでは、この上限を超えるチェックは空きスロット待ちになります。新しい手動テストの前に保存してください。これらの設定は自動の最速プールチェックには影響しません。

**DNS 保護** グループには 4 つのオプトイン設定があります（すべて既定は `false`）。

- `clear_dns_cache_on_change` は、変更した設定の保存、取り込み、再読み込み後に、実行中のデスクトップリゾルバーの応答キャッシュを消去し、Windows DNS クライアントのキャッシュ消去を試みます。下書き編集、書き込み失敗、変更のない保存ではどちらのキャッシュも消去されません。Windows サービスには独自のキャッシュがあり、再起動時に保存済み設定を読み込みます。
- `intercept_injected_dns` は、サードパーティのフィルターがリモートリゾルバーへ DNS を注入できないよう、UDP ポート 53 を 9NS 経由に強制します。オプションの NineNsFlt カーネル DNS ガードが強制します。
- `block_system_dns_tcp` は、システムリゾルバーから非ループバック宛先への平文 DNS over TCP を遮断します。ループバックは許可されます。NineNsFlt ドライバーが強制します。
- `captive_portal_and_local_bypass` は、キャプティブポータルを検出し、ローカル名（およびポータル認証トラフィック）をポータルセッションごとに最大 5 分間、アダプターの DNS へルーティングします。

**設定 → 一般 → クエリログ** にはユーザーごとの表示設定（クエリログの表示/非表示と既定のステータスフィルター）があります。これらはユーザー設定に保存され、`config.json` には入りません。

リゾルバーブラウザーは公式の [DNSCrypt 公開リゾルバーとリレーのリポジトリ](https://github.com/DNSCrypt/dnscrypt-resolvers) と同期します。ユーザー取り込みでは Markdown（`.md`/`.markdown`）、CSV、TXT を最大 8 MiB まで受け付けます。各レコードには有効な `sdns://` スタンプが必要です。

## インストールとアンインストール

Windows では、ネイティブのセットアップウィザード（`9NS-Setup-1.5.7.exe`）と MSI パッケージ（`9NS-Setup-1.5.7.msi`）がインストール、アップグレード、修復、アンインストールをサポートします。ポータブル ZIP（`9ns-windows-x64.zip`）も公開されています。

Linux では、ディストリビューションパッケージを `sudo apt install ./9ns_1.5.7_amd64.deb` または `sudo dnf install ./9ns-1.5.7.x86_64.rpm` でインストールします。パッケージにはデスクトップアプリ（`/usr/bin/9ns`）、ヘッドレスリゾルバー（`/usr/libexec/9ns/9nsd`）、2 つの systemd ユニットが含まれます。インストール時に有効化や開始は行われません。`/usr/share/9ns/config.json` のサンプルから `/etc/9ns/config.json` を作成し、`sudo systemctl enable --now 9ns.service` を実行します。別途の `9ns-dns.service` はオプトインで、ホスト DNS をリゾルバーに向けます。

前提条件、コマンドのオプション、データの保持、復旧方法は [install.md](../install/install.ja.md) をご覧ください。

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
