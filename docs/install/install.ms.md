# Pemasangan, naik taraf, pembaikan dan penyingkiran

[English](install.md) · [العربية](install.ar.md) · [Deutsch](install.de.md) · [Español](install.es.md) · [فارسی](install.fa.md) · [Français](install.fr.md) · [हिन्दी](install.hi.md) · [Հայերեն](install.hy.md) · [日本語](install.ja.md) · [한국어](install.ko.md) · **Bahasa Melayu** · [Русский](install.ru.md) · [Türkçe](install.tr.md) · [简体中文](install.zh_CN.md)

[9NS · README](../readme/README.ms.md)

Panduan ini merangkumi pemasang asli Windows `9NS-Setup-1.4.8.exe` untuk semua pengguna. Skrip pilihan Inno Setup mempunyai bestari dan pilihan tersendiri.

## Keperluan

- Windows 10 atau 11 (x64).
- Pemasang meminta hak pentadbir.
- Pemacu perlindungan DNS pilihan mesti memenuhi syarat tandatangan Windows. Aktifkan tandatangan ujian hanya jika anda memahami dan menerima risikonya.

Pemasang menyemak keserasian Windows dan x64, `tar.exe` terbina dalam, destinasi, kebenaran, ruang kosong serta proses dan perkhidmatan 9NS yang aktif.

## Pemasangan

1. Jalankan `9NS-Setup-1.4.8.exe` dan baca lesen.
2. Pilih **Typical** untuk tetapan lalai atau **Custom** untuk memilih folder dan komponen.
3. Semak pilihan dan tunggu hingga selesai. Aplikasi hanya dibuka apabila anda menekan **Finish** dengan pilihan pelancaran aktif.

Bestari permulaan dalam aplikasi berasingan daripada pemasang. Apabila bestari selesai, konfigurasi disimpan dan anda boleh memilih sama ada mahu memulakan enjin DNS. Pembatalan tidak mengubah fail. Aplikasi meminta pengesahan sebelum menggantikan konfigurasi lama yang tiada penanda siap.

Pemasangan baharu memilih pintasan desktop dan menu Mula secara lalai. Perkhidmatan dan pemacu tidak dipilih. Pemacu memerlukan versi bertandatangan yang serasi atau komputer ujian yang dikonfigurasi.

### Naik taraf

Keluar melalui dulang sistem dan hentikan perkhidmatan seperti biasa supaya DNS penyesuai dipulihkan. Hentikan `NineNsFlt` sebelum memasang semula pemacu. Pemasangan biasa tidak menamatkan proses aktif.

Folder berdaftar dikemas kini di lokasi asal. Tetapan dan sandaran DNS di `%ProgramData%\9NS` serta `config.json` di akar pemasangan dikekalkan. Komponen yang dinyahpilih kekal terpasang. Perubahan laluan perkhidmatan mengekalkan akaun, tetapan permulaan dan pemulihan. Perkhidmatan baharu bermula pada but Windows seterusnya.

### Kegagalan dan pemulihan

Manifes pemulihan menyenaraikan fail sebelum penggantian. Anda boleh mencuba semula walaupun `9ns.exe` belum disalin. Fail lain, termasuk fail baharu yang tidak tersenarai, dilindungi.

**Tiada pengembalian automatik.** Sesetengah fail mungkin telah berubah. Simpan manifes, selesaikan masalah dan cuba semula. Jika pemasangan perkhidmatan baharu gagal, pemasang cuba membatalkannya dan melaporkan sama ada pemadaman diminta atau statusnya tidak diketahui. Windows mungkin menunggu sehingga perkhidmatan berhenti dan semua pemegang ditutup.

Pemasang tidak memulakan perkhidmatan, memulakan semula Windows, mengaktifkan tandatangan ujian atau mematikan Secure Boot.

## Pemasangan tanpa pengawasan dan pilihan baris perintah

Buka PowerShell sebagai pentadbir. Pemasangan `/silent` memerlukan `/acceptlicense`. UAC kekal aktif dan aplikasi tidak dilancarkan walaupun dengan `/launch=yes`.

```powershell
$setup = Start-Process -FilePath .\9NS-Setup-1.4.8.exe -ArgumentList @(
    '/silent', '/acceptlicense', '/service=yes', '/driver=no',
    '/desktop=no', '/startmenu=yes'
) -Wait -PassThru
$setup.ExitCode
```

Huruf besar dan kecil dianggap sama. Gunakan setiap pilihan sekali sahaja.

| Pilihan | Fungsi |
| --- | --- |
| `/silent` | Sembunyikan antara muka. Pemasangan memerlukan `/acceptlicense`. |
| `/uninstall` | Alih keluar pemasangan berdaftar. |
| `/repair` | Ekstrak semula fail untuk membaiki pemasangan. |
| `/keepdata=yes\|no` | Simpan data semasa penyingkiran. (Lalai `yes`) |
| `/acceptlicense` | Terima lesen AGPL v3 yang disertakan. |
| `/dir=<absolute folder>` | Folder berdaftar atau `Program Files\9NS` untuk pemasangan baharu. |
| `/log=<absolute file>` | Cipta log UTF-8 baharu dalam folder sedia ada tanpa menulis ganti fail. |
| `/desktop=yes\|no` | Pintasan desktop. (Lalai `yes`) |
| `/startmenu=yes\|no` | Pintasan menu Mula. (Lalai `yes`) |
| `/service=yes\|no` | Daftar perkhidmatan latar. (Lalai `no`) |
| `/driver=yes\|no` | Pasang pemacu perlindungan DNS. (Lalai `no`) |
| `/launch=yes\|no` | Lancarkan selepas selesai. Sentiasa dimatikan dalam mod senyap. (Lalai `yes`) |
| `/help`, `/?` | Papar bantuan. `/silent /help` mencetak bantuan tanpa dialog. |

Apit seluruh argumen yang mengandungi ruang dengan tanda petik seperti `"/dir=C:\Program Files\9NS"`.

Log lalai `%TEMP%\9NS-Setup-<random>.log` mempunyai nama unik dan mencatat peringkat, ralat semakan awal serta amaran integrasi. Laluan dipaparkan pada skrin akhir dan konsol.

### Kod keluar pemasang

| Kod | Fungsi |
| --- | --- |
| `0` | Berjaya |
| `1` | Ralat pemasangan atau log |
| `2` | Arahan tidak sah |
| `3` | Semakan awal gagal |
| `4` | Fail utama dipasang dengan amaran integrasi atau log. Semak log untuk mengesahkan perkhidmatan dan pemacu. |
| `1602` | Dibatalkan |

Jangan gabungkan `/uninstall` dengan `/repair` atau pilihan komponen. `/dir` mesti sepadan dengan folder berdaftar. Penyingkiran senyap tidak memerlukan `/acceptlicense`.

## Penyingkiran

Pilih **Aplikasi dipasang** atau **Tambah atau alih keluar program** → **9NS** → **Nyahpasang**, atau jalankan `uninstall.exe /uninstall` dari folder berdaftar. Hak pentadbir diminta. Tetapan, log dan sandaran DNS dikekalkan secara lalai.

Pendaftaran dan manifes pemilikan yang sah diperlukan. Jika manifes hilang atau tidak boleh dibaca, semakan gagal tanpa memadam keseluruhan folder.

Contoh ini turut memadam data masa jalan yang disokong.

```powershell
$remove = Start-Process -FilePath '.\uninstall.exe' -ArgumentList @(
    '/uninstall', '/silent', '/keepdata=no', '/log=C:\temp\9ns-uninstall.log'
) -Wait -PassThru
$remove.ExitCode
```

Folder log mesti wujud dan fail log mesti baharu. Windows mengekalkan data secara lalai dalam mod senyap.

Penyahpasang menutup antara muka yang dipasang, menghentikan dan memadam perkhidmatan, menunggu pemantau dan menjalankan `9ns.exe --restore-dns` sebelum membuang fail. Ia membersihkan perkhidmatan dan pakej pemacu yang dikenal pasti, pintasan bersama, `HKCU\Software\9NS` pengguna semasa, fail manifes yang disenaraikan dan folder kosong. Entri program (ARP) hanya dibuang selepas fail berjaya dipadam. Laporan dan log menyatakan jika `uninstall.exe` perlu dipadam semasa but semula.

Fail tidak dikenali dan `config.json` di akar pemasangan sentiasa disimpan. `/keepdata=no` hanya membuang `config.json`, `system-dns-backup.json`, `service.log`, `9ns.log` dan arkib log yang dikenali dalam folder data terlindung. Folder berisi dikekalkan. Salinan mudah alih di luar folder berdaftar dibiarkan berjalan.

Semak log jika pemulihan DNS atau penyingkiran pemacu mencetuskan amaran. Jika fail gagal dipadam, entri ARP kekal untuk percubaan seterusnya.

### Kod keluar penyahpasang

| Kod | Fungsi |
| --- | --- |
| `0` | Berjaya |
| `1` | Ralat operasi atau log yang serius |
| `2` | Argumen tidak sah |
| `3` | Semakan awal gagal |
| `4` | Amaran. Semak log dan laporan akhir. |
| `1602` | Dibatalkan |

Gunakan `uninstall.bat` hanya dalam kecemasan jika `uninstall.exe` hilang. Skrip ini tidak memulihkan DNS dan jaminan pembersihan serta lognya terhad. Jalankan `9ns.exe --restore-dns` dahulu selagi tersedia, kemudian jalankan skrip sebagai pentadbir. Perintah perkhidmatan menerima `--quiet` untuk menyembunyikan dialog modal.

## Pembaikan

Jalankan `uninstall.exe /repair` atau `uninstall.exe /repair /silent` dari folder berdaftar. Pembaikan menghentikan proses yang dipasang, memulihkan DNS penyesuai dan menyimpan manifes serta penyahpasang sebelum mengekstrak semula fail.

Tetapan `%ProgramData%\9NS`, fail tidak dikenali dan versi semasa dikekalkan. `/service=yes` dan `/driver=yes` mendaftar semula komponen terpilih tanpa membuang yang lain. Log dan kod keluar pemasang terpakai. Pembaikan asli menggunakan baris perintah tanpa butang pembaikan MSI dalam Windows.

## Membina pemasang asli

Dalam MSYS2 UCRT64, bina pakej mudah alih dahulu, kemudian pemasang.

```bash
python scripts/package_windows.py
python scripts/create_setup.py
```

Penjana menggunakan semula ZIP sedia ada. Bina semula ZIP selepas perubahan aplikasi. Pilihan ini khusus untuk pemasang asli. Inno Setup menggunakan skrip berasingan.
