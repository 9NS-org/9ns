# インストール、更新、修復、アンインストール

[English](install.md) · [العربية](install.ar.md) · [Deutsch](install.de.md) · [Español](install.es.md) · [فارسی](install.fa.md) · [Français](install.fr.md) · [हिन्दी](install.hi.md) · [Հայերեն](install.hy.md) · **日本語** · [한국어](install.ko.md) · [Bahasa Melayu](install.ms.md) · [Русский](install.ru.md) · [Türkçe](install.tr.md) · [简体中文](install.zh_CN.md)

[9NS · README](../readme/README.ja.md)

このガイドは、全ユーザー向けのネイティブ Windows インストーラー `9NS-Setup-1.5.5.exe`、MSI パッケージ `9NS-Setup-1.5.5.msi`、ポータブルアーカイブ `9ns-windows-x64.zip`、ネイティブ Linux パッケージ `9ns_1.5.5_amd64.deb`、`9ns-1.5.5.x86_64.rpm`、および AppImage を対象とします。Windows のウィザードとコマンドラインオプションは、オプションの Inno Setup スクリプトとは別です。

## Linux パッケージ

Debian と RPM のパッケージは同じ内容をインストールします:

| パス | 用途 |
| --- | --- |
| `/usr/bin/9ns` | Qt デスクトップアプリケーション。通常ユーザーとして実行します。 |
| `/usr/libexec/9ns/9nsd` | `9ns.service` が使うヘッドレスリゾルバー。 |
| `/usr/libexec/9ns/9ns-dns` | `9ns-dns.service` が駆動する任意のホスト DNS 上書きヘルパー。 |
| `/usr/lib/systemd/system/9ns.service` | システムリゾルバーのユニット。 |
| `/usr/lib/systemd/system/9ns-dns.service` | ホスト DNS をリゾルバーに向けるオプトインのユニット。 |
| `/usr/share/9ns/config.json` | サービス用プロファイルのサンプル。 |
| `/usr/share/applications/9ns.desktop`、`/usr/share/icons/hicolor/scalable/apps/9ns.svg` | デスクトップエントリとアイコン。 |
| `/usr/share/doc/9ns/copyright` | AGPL-3.0 ライセンス本文。 |

`sudo apt install ./9ns_1.5.5_amd64.deb` または `sudo dnf install ./9ns-1.5.5.x86_64.rpm` でインストールします。インストール時にユニットの有効化や開始は行わず、`/etc/resolv.conf` にも触れません。

### システムサービスの設定と開始

```bash
sudo install -d -m 0700 /etc/9ns
sudo install -o root -g root -m 0600 /usr/share/9ns/config.json /etc/9ns/config.json
sudo systemctl enable --now 9ns.service
systemctl status 9ns.service
```

サービスは `CAP_NET_BIND_SERVICE` 付きの動的な非特権ユーザーとして実行され、systemd credential を通じてプロファイルを読み込み、systemd に準備完了を報告します。`/etc/9ns/config.json` がない場合は起動を拒否します。何も起動せずにプロファイルを検証するには `/usr/libexec/9ns/9nsd --check /etc/9ns/config.json` を使います。

デスクトップアプリは独自のプレビュー設定を `~/.config/9ns/config.json` に書き込み、ポート 1053 で待ち受けるため、サービスと競合しません。サービスプロファイルの `system_dns: true` のみがシステムルーティングを要求します。

### 任意のホスト DNS

`9ns-dns.service` は既定で無効です。ホスト DNS を 9NS 経由にルーティングするには:

```bash
sudo systemctl enable --now 9ns-dns.service
```

`/etc/9ns/dns-override.conf` を書き込み、自分が作成していないファイルには触れません。停止すると以前のリゾルバー動作に戻ります。

### アップグレードと削除

```bash
sudo apt install ./9ns_1.5.5_amd64.deb   # または: sudo dnf upgrade -y ./9ns-1.5.5.x86_64.rpm
sudo apt remove 9ns                      # または: sudo dnf remove 9ns
```

アップグレードはヘルパーを置き換える前にサービスを停止し、確認のため停止したままにします。削除は両ユニットを停止し、上書き設定を削除し、`/etc/9ns/` とデスクトップアプリの `~/.config/9ns/` には触れません。

### その他の Linux 成果物

対応する DEB/RPM のないディストリビューション向けに AppImage (`9ns-1.5.5-x86_64.AppImage`) も公開しています。実行可能にして直接実行してください。systemd には登録されません。Windows 用ポータブルアーカイブ `9ns-windows-x64.zip` は、セットアップ生成器と手動デプロイで使うビルド成果物です。通常利用ではネイティブインストーラーを推奨します。

## Windows インストーラー

2 つのネイティブパッケージを公開しています: `9NS-Setup-1.5.5.exe`（以下で説明するウィザードおよびコマンドラインインストーラー）と `9NS-Setup-1.5.5.msi`（エンタープライズ配布用の MSI ラッパー）。MSI は `INSTALLSERVICE` と `INSTALLDRIVER` プロパティを公開し、EXE と同じ既定コンポーネントに従います。対話的なインストールでは EXE を、デプロイツールが MSI を要求する場合は MSI を使ってください。

## 必要な環境

- Windows 10 または 11（x64）。
- 管理者権限。インストーラーが昇格を求めます。
- オプションの DNS 保護ドライバーは Windows の署名要件を満たす必要があります。テスト署名はリスクを理解し受け入れた場合のみ有効にしてください。

Windows と x64 の互換性、標準の `tar.exe`、保存先、権限、空き容量、実行中の 9NS プロセスとサービスを確認します。

## インストール

1. `9NS-Setup-1.5.5.exe` を起動し、ライセンスを確認します。
2. 既定の設定なら **Typical**、保存先と構成を選ぶなら **Custom** を選択します。
3. 内容を確認し、完了を待ちます。起動を選択して **Finish** を押したときだけアプリが開きます。

新規インストール時はデスクトップとスタートメニューのショートカットが選択済みです。バックグラウンドサービスとカーネル DNS ガードは既定では未選択です。ドライバーのインストールには互換性のある署名済みドライバーか、適切に設定されたテストマシンが必要です。

アプリの初回起動ウィザードはインストーラーとは別です。アプリで **Finish** を選択して設定を保存し、その後で DNS エンジンを開始するか決めてください。キャンセルしても設定ファイルは変わりません。以前のインストールから有効な設定が残っているが完了マーカーがない場合は、置き換える前にアプリが確認を求めます。

### 既存のインストールの更新

更新前には、通知領域から 9NS を終了し、サービスを正常に停止してアダプターの DNS を元に戻します。カーネルドライバーの再導入前には `NineNsFlt` を停止します。通常のセットアップは実行中のアプリやサービスを強制終了しません。

登録先で更新し、`%ProgramData%\9NS` の設定と DNS バックアップ、インストール先直下の `config.json` を保持します。選択を外した既存の構成要素も残ります。サービスのパス変更時もアカウント、起動、回復の設定を保持します。新規サービスは次回の Windows 起動時に開始します。

### 失敗時の復旧

置換前に対象ファイルを復旧用マニフェストに記録します。`9ns.exe` のコピー前でも再試行できます。新たに追加されたものを含め、管理外のファイルは保護されます。

**自動ロールバックはありません。** 一部のファイルは更新済みの場合があります。マニフェストを残し、原因を解消して再実行してください。新規サービスの登録に失敗すると取り消しを試み、削除要求の有無や状態不明を報告します。実際の削除はサービスが停止しハンドルが閉じるまで保留されることがあります。

サービスの開始、Windows の再起動、テスト署名の有効化、セキュアブートの無効化は行いません。

## 無人インストールとコマンドラインオプション

管理者として PowerShell を開きます。`/silent` でのインストールには `/acceptlicense` が必要です。UAC は有効なままで、`/launch=yes` を指定しても起動しません。

```powershell
$setup = Start-Process -FilePath .\9NS-Setup-1.5.5.exe -ArgumentList @(
    '/silent', '/acceptlicense', '/service=yes', '/driver=no',
    '/desktop=no', '/startmenu=yes'
) -Wait -PassThru
$setup.ExitCode
```

大文字と小文字は区別されません。各項目は一度だけ指定できます。

| オプション | 説明 |
| --- | --- |
| `/silent` | 画面を非表示にします。インストールには `/acceptlicense` が必要です。 |
| `/uninstall` | 登録済みのアプリを削除します。 |
| `/repair` | 同梱ファイルを再展開して修復します。 |
| `/keepdata=yes\|no` | 削除時にデータを保持します。 (既定値 `yes`) |
| `/acceptlicense` | 同梱の AGPL v3 に同意します。 |
| `/dir=<absolute folder>` | 登録先を使います。新規の場合は `Program Files\9NS` です。 |
| `/log=<absolute file>` | 既存のフォルダーに UTF-8 ログを新規作成します。上書きはしません。 |
| `/desktop=yes\|no` | デスクトップのショートカット。 (既定値 `yes`) |
| `/startmenu=yes\|no` | スタートメニューのショートカット。 (既定値 `yes`) |
| `/service=yes\|no` | サービスを登録します。 (既定値 `no`) |
| `/driver=yes\|no` | DNS 保護ドライバーを導入します。 (既定値 `no`) |
| `/launch=yes\|no` | 完了後に起動します。サイレント時は常に無効です。 (既定値 `yes`) |
| `/help`, `/?` | ヘルプを表示します。`/silent /help` はダイアログなしで出力します。 |

空白を含む引数は `"/dir=C:\Program Files\9NS"` のように全体を引用符で囲みます。

既定のログ `%TEMP%\9NS-Setup-<random>.log` は一意の名前で、進行状況、事前確認の失敗、連携時の警告を記録します。完了画面とコンソールにパスが表示されます。

インストーラーの終了コード:

| コード | 説明 |
| --- | --- |
| `0` | 成功 |
| `1` | インストールまたはログの失敗 |
| `2` | コマンドが無効 |
| `3` | 事前確認に失敗 |
| `4` | 主要ファイルの導入は成功しましたが、連携またはログに警告があります。サービスとドライバーの状態をログで確認してください。 |
| `1602` | キャンセル |

`/uninstall` は `/repair` や構成要素の指定と併用できません。`/dir` は登録先と一致させます。サイレント削除には `/acceptlicense` は不要です。

## アンインストール

Windows の**インストールされているアプリ**または**プログラムの追加と削除**で **9NS** → **アンインストール**を選ぶか、登録先で `uninstall.exe /uninstall` を実行します。管理者権限が必要です。既定では設定、ログ、DNS バックアップを保持します。

登録情報と有効な所有ファイルのマニフェストが必要です。ファイルがない場合や読めない場合は事前確認で停止し、フォルダーを一括削除しません。

次の例では削除対象の実行時データも消去します。

```powershell
$remove = Start-Process -FilePath '.\uninstall.exe' -ArgumentList @(
    '/uninstall', '/silent', '/keepdata=no', '/log=C:\temp\9ns-uninstall.log'
) -Wait -PassThru
$remove.ExitCode
```

ログの親フォルダーは既存、ファイルは新規である必要があります。Windows のサイレント削除は既定でデータを保持します。

インストール済みの画面を閉じ、サービスを停止して削除し、監視プロセスの終了を待ち、ファイル削除前に `9ns.exe --restore-dns` を実行します。ドライバーサービス、特定済みのパッケージ、共有ショートカット、現在のユーザーの `HKCU\Software\9NS`、管理対象ファイルと空フォルダーを削除します。プログラム一覧の登録（ARP）はファイル削除成功後に消えます。`uninstall.exe` の削除に再起動が必要な場合は報告とログに表示されます。

管理外ファイルとインストール先直下の `config.json` は常に残ります。`/keepdata=no` は保護されたデータフォルダー内の `config.json`, `system-dns-backup.json`, `service.log`, `9ns.log` と認識済みの過去ログだけを消去します。空でないフォルダーは残し、登録先外のポータブル版は停止対象にしません。

DNS の復元やドライバー削除の警告はログで確認します。ファイル削除に失敗すると再試行用に ARP 登録が残ります。

アンインストーラーの終了コード:

| コード | 説明 |
| --- | --- |
| `0` | 成功 |
| `1` | 処理またはログの重大なエラー |
| `2` | 引数が無効 |
| `3` | 事前確認に失敗 |
| `4` | 警告あり。ログと完了報告を確認してください。 |
| `1602` | キャンセル |

`uninstall.bat` は `uninstall.exe` がない場合の緊急用です。DNS 復元機能がなく、削除やログの保証も限定的です。実行可能なうちに `9ns.exe --restore-dns` を実行し、続いて管理者としてスクリプトを実行します。サービスコマンドでは `--quiet` でモーダル画面を抑制できます。

## 修復

登録先で `uninstall.exe /repair` または `uninstall.exe /repair /silent` を実行します。対象プロセスを停止して DNS を復元し、復旧マニフェストとアンインストーラーを保存してから同梱ファイルを再展開します。

`%ProgramData%\9NS` の設定、管理外ファイル、現在のバージョンは維持されます。`/service=yes` と `/driver=yes` は対象を再登録し、未選択のものも残します。ログと終了コードはインストール時と共通です。修復はコマンドラインで行います。Windows に MSI の修復ボタンは表示されません。

## ネイティブインストーラーの作成

MSYS2 UCRT64 シェルで、まずポータブルパッケージを作成し、次を実行します:

```bash
python scripts/package_windows.py
python scripts/create_setup.py
```

セットアップ生成器は既存のポータブル ZIP を再利用するので、アプリ変更後は ZIP を再作成してください。これらのウィザードとオプションはネイティブインストーラー用で、別途のオプション Inno Setup スクリプトには適用されません。
