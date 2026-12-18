# Pemasangan, naik taraf, pembaikan dan penyingkiran

[English](install.md) · [العربية](install.ar.md) · [Deutsch](install.de.md) · [Español](install.es.md) · [فارسی](install.fa.md) · [Français](install.fr.md) · [हिन्दी](install.hi.md) · [Հայերեն](install.hy.md) · [日本語](install.ja.md) · [한국어](install.ko.md) · **Bahasa Melayu** · [Русский](install.ru.md) · [Türkçe](install.tr.md) · [简体中文](install.zh_CN.md)

[9NS · README](../readme/README.ms.md)

Panduan ini merangkumi pemasang asli Windows `9NS-Setup-1.5.4.exe` untuk semua pengguna, pakej MSI `9NS-Setup-1.5.4.msi`, arkib mudah alih `9ns-windows-x64.zip`, pakej Linux natif `9ns_1.5.4_amd64.deb`, `9ns-1.5.4.x86_64.rpm`, dan AppImage. Bestari dan pilihan baris perintah Windows berasingan daripada skrip Inno Setup pilihan.

## Pakej Linux

Pakej Debian dan RPM memasang muatan yang sama:

| Laluan | Tujuan |
| --- | --- |
| `/usr/bin/9ns` | Aplikasi desktop Qt, dijalankan sebagai pengguna biasa. |
| `/usr/libexec/9ns/9nsd` | Penyelesai tanpa kepala yang digunakan oleh `9ns.service`. |
| `/usr/libexec/9ns/9ns-dns` | Pembantu pembatalan DNS hos pilihan, digerakkan oleh `9ns-dns.service`. |
| `/usr/lib/systemd/system/9ns.service` | Unit penyelesai sistem. |
| `/usr/lib/systemd/system/9ns-dns.service` | Unit opt-in yang mengarahkan DNS hos ke penyelesai. |
| `/usr/share/9ns/config.json` | Sampel profil perkhidmatan. |
| `/usr/share/applications/9ns.desktop`, `/usr/share/icons/hicolor/scalable/apps/9ns.svg` | Masukan desktop dan ikon. |
| `/usr/share/doc/9ns/copyright` | Teks lesen AGPL-3.0. |

Pasang dengan `sudo apt install ./9ns_1.5.4_amd64.deb` atau `sudo dnf install ./9ns-1.5.4.x86_64.rpm`. Pemasangan tidak pernah mendayakan atau memulakan unit dan tidak pernah menyentuh `/etc/resolv.conf`.

### Konfigurasikan dan mulakan perkhidmatan sistem

```bash
sudo install -d -m 0700 /etc/9ns
sudo install -o root -g root -m 0600 /usr/share/9ns/config.json /etc/9ns/config.json
sudo systemctl enable --now 9ns.service
systemctl status 9ns.service
```

Perkhidmatan berjalan sebagai pengguna tanpa hak istimewa dinamik dengan `CAP_NET_BIND_SERVICE`, membaca profil melalui kelayakan systemd, dan melaparkan kesediaan kepada systemd. Ia enggan bermula tanpa `/etc/9ns/config.json`. Sahkan profil tanpa memulakan apa-apa menggunakan `/usr/libexec/9ns/9nsd --check /etc/9ns/config.json`.

Aplikasi desktop menulis konfigurasi pratontonnya sendiri ke `~/.config/9ns/config.json` dan mendengar pada port 1053, jadi ia tidak pernah berkonflik dengan perkhidmatan. Hanya `system_dns: true` dalam profil perkhidmatan meminta penghalaan sistem.

### DNS hos pilihan

`9ns-dns.service` dinyahaktifkan secara lalai. Untuk menghala DNS hos melalui 9NS:

```bash
sudo systemctl enable --now 9ns-dns.service
```

Ia menulis `/etc/9ns/dns-override.conf` dan enggan menyentuh fail yang tidak diciptanya. Hentikan ia untuk memulihkan kelakuan penyelesai sebelumnya.

### Naik taraf dan penyingkiran

```bash
sudo apt install ./9ns_1.5.4_amd64.deb   # atau: sudo dnf upgrade -y ./9ns-1.5.4.x86_64.rpm
sudo apt remove 9ns                        # atau: sudo dnf remove 9ns
```

Naik taraf menghentikan perkhidmatan sebelum menggantikan pembantu dan membiarkannya berhenti untuk semakan. Penyingkiran menghentikan kedua-dua unit, membuang pembatalan, dan meninggalkan `/etc/9ns/` serta `~/.config/9ns/` aplikasi desktop tanpa disentuh.

### Artifak Linux lain

AppImage (`9ns-1.5.4-x86_64.AppImage`) turut diterbitkan untuk edisi tanpa DEB/RPM yang sepadan. Tandakan ia boleh laksana dan jalankan terus; ia tidak didaftarkan dengan systemd. Arkib mudah alih Windows `9ns-windows-x64.zip` ialah artifak binaan yang digunakan oleh penjana pemasangan dan untuk penempatan manual; utamakan pemasang asli untuk kegunaan biasa.

## Pemasang Windows

Dua pakej asli diterbitkan: `9NS-Setup-1.5.4.exe` (bestari dan pemasang baris perintah yang diterangkan di bawah) dan `9NS-Setup-1.5.4.msi` (balut MSI untuk penempatan perusahaan). MSI mendedahkan sifat `INSTALLSERVICE` dan `INSTALLDRIVER` dan mengikut lalai komponen yang sama seperti EXE. Utamakan EXE untuk pemasangan interaktif dan MSI apabila alat penempatan anda memerlukan MSI.

## Keperluan

- Windows 10 atau 11 (x64).
- Pemasang meminta hak pentadbir.
- Pemacu perlindungan DNS pilihan mesti memenuhi syarat tandatangan Windows. Aktifkan tandatangan ujian hanya jika anda memahami dan menerima risikonya.

Pemasang menyemak keserasian Windows dan x64, `tar.exe` terbina dalam, destinasi, kebenaran, ruang kosong serta proses dan perkhidmatan 9NS yang aktif.

## Pemasangan

1. Jalankan `9NS-Setup-1.5.4.exe` dan baca lesen.
2. Pilih **Typical** untuk tetapan lalai atau **Custom** untuk memilih folder dan komponen.
3. Semak pilihan dan tunggu hingga selesai. Aplikasi hanya dibuka apabila anda menekan **Finish** dengan pilihan pelancaran aktif.

Pemasangan baharu memilih pintasan desktop dan menu Mula secara lalai. Perkhidmatan latar dan pengawal DNS kernel tidak dipilih secara lalai. Memasang pemacu memerlukan pemacu bertandatangan yang serasi atau komputer ujian yang dikonfigurasi dengan betul.

Bestari permulaan pertama aplikasi berasingan daripada pemasang. Pilih **Finish** dalam aplikasi untuk menyimpan konfigurasinya, kemudian putuskan sama ada mahu memulakan enjin DNS. Pembatalan meninggalkan fail konfigurasi tanpa perubahan. Jika konfigurasi sah dipelihara daripada pemasangan lama tetapi tiada penanda siap, aplikasi bertanya sebelum menggantikannya.

### Naik taraf pemasangan sedia ada

Sebelum naik taraf, keluar dari 9NS melalui menu dulang dan hentikan perkhidmatan latarnya seperti biasa supaya ia boleh memulihkan DNS penyesuai. Jika memasang semula pemacu kernel, hentikan `NineNsFlt` dahulu. Pemasangan biasa tidak menamatkan proses aplikasi atau perkhidmatan yang sedang berjalan.

Pemasangan berdaftar dinaik taraf di lokasi asal. Tetapan dan sandaran DNS dalam `%ProgramData%\9NS` dikekalkan, begitu juga `config.json` peringkat akar dalam folder pemasangan. Integrasi yang tidak dipilih kekal terpasang dan tidak dibuang. Tetapan akaun perkhidmatan, permulaan dan pemulihan sedia ada dikekalkan apabila laluan boleh laksana perkhidmatan dikemas kini. Perkhidmatan yang baru didaftarkan bermula pada but Windows seterusnya.

### Kegagalan pemasangan dan pemulihan

Pemasangan merekod pemilikan fail yang dirancang sebelum menggantikan fail muatan. Jika pemasangan gagal, manifes pemulihan yang direkod boleh digunakan untuk mencuba semula walaupun `9ns.exe` belum disalin. Fail tidak diketahui dipeliharkan; pemasang tidak akan menulis ganti fail baharu yang tiada pemilik.

**Tiada pengembalian automatik.** Sesetengah fail mungkin telah dikemas kini apabila pemasangan gagal. Selesaikan masalah yang dilaporkan dan jalankan semula pemasangan; jangan padam manifes pemulihan. Jika perkhidmatan yang baru dicipta gagal dipasang, pemasangan meminta pengembalian dan melaporkan sama ada pemadaman diminta atau keadaan akhir tidak diketahui. Windows mungkin menangguhkan penyingkiran fizikal sehingga perkhidmatan berhenti dan pemegangnya ditutup.

Pemasangan tidak memulakan perkhidmatan latar, memulakan semula Windows, mengaktifkan tandatangan ujian atau mematikan Secure Boot.

## Pemasangan tanpa pengawasan dan pilihan baris perintah

Jalankan pemasangan tanpa pengawasan dari sesi PowerShell yang ditinggikan. `/silent` memerlukan `/acceptlicense` untuk pemasangan, tidak memintas UAC, dan tidak pernah melancarkan aplikasi walaupun `/launch=yes` diberikan.

```powershell
$setup = Start-Process -FilePath .\9NS-Setup-1.5.4.exe -ArgumentList @(
    '/silent', '/acceptlicense', '/service=yes', '/driver=no',
    '/desktop=no', '/startmenu=yes'
) -Wait -PassThru
$setup.ExitCode
```

Suis yang disokong tidak mengira huruf besar/kecil dan tidak boleh diulang:

| Suis | Makna / lalai |
| --- | --- |
| `/silent` | Jalankan tanpa UI pemasangan. Pemasangan juga memerlukan `/acceptlicense`. |
| `/uninstall` | Alih keluar pemasangan asli berdaftar. |
| `/repair` | Baiki pemasangan asli berdaftar dengan mengekstrak semula muatannya. |
| `/keepdata=yes\|no` | Pilihan data semasa penyingkiran; lalai `yes` (kekalkan data). |
| `/acceptlicense` | Terima lesen AGPL v3 yang disertakan. |
| `/dir=<absolute folder>` | Folder berdaftar sedia ada, atau `Program Files\9NS` untuk pemasangan baharu. |
| `/log=<absolute file>` | Tulis fail log UTF-8 baharu. Folder induk mesti sudah wujud; fail sedia ada tidak ditulis ganti. |
| `/desktop=yes\|no` | Pintasan desktop. Lalai `yes`. |
| `/startmenu=yes\|no` | Pintasan menu Mula. Lalai `yes`. |
| `/service=yes\|no` | Daftar perkhidmatan latar. Lalai `no`. |
| `/driver=yes\|no` | Pasang pengawal DNS kernel. Lalai `no`. |
| `/launch=yes\|no` | Lancarkan apabila pemasangan selesai. Lalai `yes` dan sentiasa dilumpuhkan dalam mod senyap. |
| `/help` atau `/?` | Papar pilihan. `/silent /help` mencetak bantuan tanpa dialog. |

Apit seluruh argumen yang mengandungi ruang, contohnya `"/dir=C:\Program Files\9NS"`.

Secara lalai, pemasangan menulis `%TEMP%\9NS-Setup-<random>.log` bernama unik dengan peringkat pemasangan, kegagalan pra-pemasangan, dan amaran integrasi. Skrin akhir dan output konsol mengenal pasti laluannya.

Kod keluar pemasang:

| Kod | Makna |
| --- | --- |
| `0` | Berjaya. |
| `1` | Kegagalan pemasangan atau log. |
| `2` | Baris perintah tidak sah. |
| `3` | Semakan pra-pemasangan gagal. |
| `4` | Fail teras dipasang dengan amaran integrasi atau log. Semak log; kod ini tidak mengesahkan pemasangan perkhidmatan atau pemacu. |
| `1602` | Dibatalkan. |

`/uninstall` dan `/repair` tidak boleh digabungkan. Suis komponen pemasangan tidak diterima dengan `/uninstall`; `/dir` tidak boleh menunjuk ke folder lain daripada pemasangan berdaftar. Penyingkiran senyap tidak memerlukan `/acceptlicense`.

## Penyingkiran

Gunakan **Aplikasi dipasang** (atau **Tambah atau alih keluar program**) Windows → **9NS** → **Nyahpasang**, atau jalankan `uninstall.exe /uninstall` dari folder pemasangan berdaftar. Penyahpasang asli meminta hak pentadbir. Mengekalkan tetapan, log dan data sandaran DNS ialah lalai.

Penyahpasang memerlukan pemasangan berdaftar dan manifes pemilikan yang sah. Manifes yang hilang atau tidak boleh dibaca ialah kegagalan pra-semakan; ia tidak pernah dianggap kebenaran untuk memadam folder pemasangan secara rekursif.

Contoh penyingkiran senyap yang membuang data masa jalan yang disokong:

```powershell
$remove = Start-Process -FilePath '.\uninstall.exe' -ArgumentList @(
    '/uninstall', '/silent', '/keepdata=no', '/log=C:\temp\9ns-uninstall.log'
) -Wait -PassThru
$remove.ExitCode
```

Folder induk log mesti sudah wujud dan fail log mesti belum wujud. Arahan penyingkiran Windows yang senyap mengekalkan data secara lalai.

Pembongkaran menutup GUI yang dipasang, menghentikan dan memadam perkhidmatannya, menunggu pengawasnya, dan menjalankan `9ns.exe --restore-dns` sebelum membuang fail aplikasi. Ia kemudian mengendalikan perkhidmatan pemacu dan pakej pemacu yang dikenal pasti, pintasan bersama, `HKCU\Software\9NS` pengguna semasa, serta fail milik manifes dan folder kosong. Entri ARP hanya dibuang selepas penyingkiran fail berjaya. `uninstall.exe` yang sedang berjalan mungkin perlu dipadam semasa but semula; laporan akhir dan log menunjukkan perkara ini.

Fail tidak diketahui dan `config.json` peringkat akar dalam folder pemasangan sentiasa dipeliharkan. `/keepdata=no` hanya membuang `config.json`, `system-dns-backup.json`, `service.log`, `9ns.log`, dan putaran log yang dikenali dalam direktori data terlindung. Folder tidak kosong dikekalkan. Tiada salinan mudah alih di luar folder berdaftar yang sengaja dihentikan.

Kegagalan pemulihan DNS dan penyingkiran pemacu dilaporkan sebagai amaran. Semak log sebelum menganggap DNS penyesuai dan keadaan pemacu sudah bersih. Penyingkiran fail yang gagal mengekalkan entri ARP untuk percubaan semula.

Kod keluar penyahpasang:

| Kod | Makna |
| --- | --- |
| `0` | Berjaya. |
| `1` | Kegagalan operasi atau log yang serius. |
| `2` | Argumen tidak sah. |
| `3` | Kegagalan pra-semakan. |
| `4` | Amaran; semak log dan laporan akhir. |
| `1602` | Dibatalkan. |

`uninstall.bat` hanyalah sandaran kecemasan jika `uninstall.exe` hilang. Ia **tidak setara** dengan penyahpasang asli: ia tidak memulihkan DNS penyesuai dan tidak memberikan jaminan pembersihan atau pengelogan yang sama. Jalankan ia sebagai pentadbir, dan pulihkan DNS dahulu dengan `9ns.exe --restore-dns` selagi boleh laksana itu masih tersedia. Operasi baris perintah perkhidmatan juga menerima `--quiet` untuk menyekat dialog modal.

## Pembaikan

Jalankan `uninstall.exe /repair` atau `uninstall.exe /repair /silent` dari pemasangan berdaftar. Pembaikan menghentikan proses yang dipasang, memulihkan DNS penyesuai, dan mengekstrak semula muatan aplikasi yang disertakan. Manifes pemulihan dan penyahpasang disimpan sebelum penggantian muatan.

Pembaikan membiarkan tetapan `%ProgramData%\9NS` dan fail tidak diketahui tanpa disentuh. Ia bukan set semula kilang atau naik taraf ke versi lebih baharu. Suis komponen seperti `/service=yes` dan `/driver=yes` mendaftar semula integrasi terpilih; integrasi yang tidak dipilih tidak dibuang. Kontrak log pemasangan dan kod keluar terpakai. Pembaikan ialah mod baris perintah, bukan butang Pembaikan Windows bukan-MSI yang diiklankan.

## Bina pemasang asli

Dalam shell MSYS2 UCRT64, bina pakej mudah alih dahulu, kemudian jalankan:

```bash
python scripts/package_windows.py
python scripts/create_setup.py
```

Penjana pemasangan menggunakan semula ZIP mudah alih sedia ada, jadi bina semula ZIP itu selepas perubahan aplikasi. Pilihan bestari dan baris perintah ini terpakai pada pemasang asli, bukan skrip Inno Setup pilihan berasingan.
