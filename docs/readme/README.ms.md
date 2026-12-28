<div align="center">

<img src="../../src/resources/9ns-mark.svg" alt="9NS" width="128" height="128">

# 9NS

**Klien DNS sistem lanjutan untuk Windows dan Linux**

[English](../../README.md) · [العربية](README.ar.md) · [Deutsch](README.de.md) · [Español](README.es.md) · [فارسی](README.fa.md) · [Français](README.fr.md) · [हिन्दी](README.hi.md) · [Հայերեն](README.hy.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · **Bahasa Melayu** · [Русский](README.ru.md) · [Türkçe](README.tr.md) · [简体中文](README.zh_CN.md)

</div>

<div align="center">
  <img src="../Main.png" alt="Tetingkap utama 9NS dengan bar sisi Logs, DNS dan Settings serta jadual DNS Servers" width="900">
</div>

## Gambaran keseluruhan

**9NS** ialah klien, proksi dan enjin penghalaan DNS untuk Windows 10 dan 11 (x64) serta Linux (x86_64). Aplikasi ini menerima pertanyaan DNS sistem pada port setempat 53 dan menghala ke pelayan huluan, pengangkutan tersulit, kumpulan pelayan dan peraturan penapisan yang boleh dikonfigurasi.

Rujuk [install.md](../install/install.ms.md) untuk pemasangan, naik taraf, pemasangan tanpa pengawasan, pembaikan dan penyingkiran.

## Ciri

- **DNS tersulit:** DNS over HTTPS (DoH), DoH over HTTP/3 (jenis doh3 disimpan tetapi belum dilaksanakan), DNS over TLS (DoT), DNS over QUIC (DoQ), DNSCrypt dan Oblivious DoH (ODoH); DNS biasa juga tersedia.
- **Pemilihan penyelesai:** Konfigurasikan pelayan dan kumpulan huluan menggunakan failover, pelayan terpantas, pusingan robin atau pilihan rawak. Pilihan EDNS setiap huluan merangkumi saiz muatan, awalan subnets klien, NSID, kuki dan pilihan tersuai.
- **Peraturan dan penapisan:** Halakan atau sekat domain mengikut corak dan jenis pertanyaan. Import fail hosts dan senarai sekatan.
- **DNSSEC:** Sahkan respons huluan selamat dan laporkan hasil selamat, tidak selamat, tidak sah atau tidak dapat ditentukan.
- **Kawalan privasi:** Gelung balik dwi-tindanan, pengurangan kebocoran berbilang rumah, dan pengawas yang boleh memulihkan DNS penyesuai selepas penutupan tidak dijangka. Kawalan dasar DNS pilihan menyekat DNS yang disuntik, menyekat DNS TCP sistem, dan memintas DNS setempat semasa log masuk portal tawanan.
- **Alat pertanyaan:** Tatal sejarah pertanyaan langsung, periksa butiran paket ternyahkod dan mentah, cari dan tapis hasil, serta semak kependaman.
- **Pelayar penyelesai:** Cari penyelesai dan geganti awam, uji kependaman, isih dan tapis entri, serta import senarai Markdown, CSV atau TXT. Senarai yang diimport menggantikan katalog yang dipaparkan sehingga muat turun semula daripada web.
- **Integrasi pilihan:** Jalankan perkhidmatan latar Windows atau penyelesai systemd Linux, dayakan pemacu pengawal DNS kernel, atau sediakan proksi pemajuan SOCKS/HTTP CONNECT yang hanya mendengar pada gelung balik.
- **[Personal DNS Servers](../dnsserver/SERVER.md):** Pasang dan urus pelayan DNS Linux melalui SSH.
- **DNS Checker:** Masukkan URL atau nama hos semasa enjin 9NS berjalan.

Rujuk [features.md](../features/features.ms.md) untuk butiran protokol, alat antara muka, import senarai dan had proksi.

## Keperluan

### Windows

- Windows 10 atau 11 (x64).
- Hak pentadbir untuk mengurus DNS setempat dan tetapan penyesuai rangkaian.
- Pemacu kernel pilihan memerlukan Windows Driver Kit dan sijil tandatangan yang dipercayai atau konfigurasi tandatangan ujian.

### Linux

- Edisi x86_64 dengan systemd (Debian, Ubuntu, Fedora dan RHEL ialah sasaran yang layak).
- Qt 6.12.1, OpenSSL 3 dengan QUIC dan HPKE, libsodium, libcurl dan libsystemd.
- Hak pentadbir untuk menjalankan `9ns.service` yang dibungkus pada port 53. Aplikasi desktop berjalan sebagai pengguna biasa dan pratonton pada port 1053.

## Pembinaan

Bina dari shell MSYS2 UCRT64 dengan CMake, Ninja, Qt 6.12.1, GCC 16.2.x, C++26, OpenSSL, libsodium, libssh dan nlohmann-json:

```bash
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR="$(cygpath -m "$MSYSTEM_PREFIX")"
cmake --build build-win
```

Pada Linux, bina secara natif dengan CMake, Ninja dan rantaian alat yang sama:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

Bina `9ns_1.5.7_amd64.deb` atau `9ns-1.5.7.x86_64.rpm` dengan `-DNS9_FORMAT=DEB` atau `-DNS9_FORMAT=RPM` dan `cpack`. Lihat [CONTRIBUTING.md](../../CONTRIBUTING.md) untuk penetapan rantaian alat penuh dan peraturan pembungkusan.

Pada Linux, [`scripts/setup-mxe-cross.sh`](../../scripts/setup-mxe-cross.sh) tidak lagi diperlukan untuk binaan natif; skrip itu kekal untuk binaan silang binari Windows dari Linux. Lihat [CONTRIBUTING.md](../../CONTRIBUTING.md) untuk butiran binaan, ujian dan pembungkusan.

## Konfigurasi

Pada Windows, konfigurasi aplikasi disimpan di `%ProgramData%\9NS\config.json`. Pada Linux, profil perkhidmatan ialah `/etc/9ns/config.json` dan pratonton desktop ialah `~/.config/9ns/config.json`. Tetapan proksi pilihan dan contoh lengkap didokumenkan dalam [`src/config/config.example.json`](../../src/config/config.example.json).

### Permulaan pertama dan tetapan DNS

Selesaikan bestari permulaan pertama untuk menyimpan `"First start wizard": true` dalam `config.json`. Batal meninggalkan fail tanpa perubahan dan bestari muncul semula pada pelancaran seterusnya. Jika anda sudah mempunyai konfigurasi tanpa penanda ini, 9NS bertanya sebelum menggantikannya. Menyimpan dan memulakan enjin ialah pilihan berasingan. Bestari menambah peraturan **Lalai** yang boleh disunting, bermula sebagai padanan semua (`*`) dan menggunakan pelayan atau kumpulan lalai semasa. Ia kekal di hujung dan tidak boleh dipadam dalam antara muka Peraturan; peraturan baharu masuk di atasnya.

Dalam **Tetapan → DNS → Pengesahan & Diagnostik**, **Nama hos ujian** (`test_hostname`) lalai ialah `example.com`. Pelayan yang diuji menerima nama ini, jadi pilih nama hos awam. **Semakan pelayan serentak** (`concurrent_server_checks`) lalai ialah 10 (julat 1–64). Dalam pelayar Penyelesai Awam, semakan melebihi had itu menunggu slot kosong. Simpan sebelum memulakan ujian manual baharu; tetapan ini tidak mengawal semakan Fastest-pool automatik.

Kumpulan **Perlindungan DNS** mengandungi empat tetapan opt-in (semua lalai `false`):

- `clear_dns_cache_on_change` mengosongkan cache balasan penyelesai desktop yang sedang berjalan dan cuba mengosongkan cache klien DNS Windows selepas konfigurasi yang berubah disimpan, diimport atau dimuat semula. Suntingan draf, tulisan gagal dan simpan tanpa perubahan tidak mengosongkan mana-mana cache. Perkhidmatan Windows mempunyai cache tersendiri dan membaca tetapan tersimpan semasa permulaan semula.
- `intercept_injected_dns` memaksa UDP port 53 melalui 9NS supaya penapis pihak ketiga tidak boleh menyuntik DNS ke arah penyelesai jauh. Dikuatkuasakan oleh pengawal DNS kernel NineNsFlt pilihan.
- `block_system_dns_tcp` menyekat DNS biasa melalui TCP dari penyelesai sistem ke destinasi bukan loopback. Loopback kekal dibenarkan. Juga dikuatkuasakan oleh pemacu NineNsFlt.
- `captive_portal_and_local_bypass` mengesan portal tawanan dan menghala nama setempat (serta trafik log masuk portal) ke DNS penyesuai sehingga lima minit setiap sesi portal.

**Tetapan → Umum → Log Kuiri** memegang keutamaan paparan setiap pengguna (tunjuk/sembunyikan Log Kuiri dan penapis status lalai). Ia disimpan dalam tetapan pengguna, bukan dalam `config.json`.

Pelayar penyelesai disegerakkan dengan [repositori penyelesai dan geganti awam DNSCrypt](https://github.com/DNSCrypt/dnscrypt-resolvers) rasmi. Import pengguna menerima fail Markdown (`.md`/`.markdown`), CSV dan TXT sehingga 8 MiB; setiap rekod mesti mengandungi cap `sdns://` yang sah.

## Pemasangan dan penyingkiran

Pada Windows, bestari pemasangan natif (`9NS-Setup-1.5.7.exe`) dan pakej MSI (`9NS-Setup-1.5.7.msi`) menyokong pemasangan, naik taraf, pembaikan dan penyingkiran. ZIP mudah alih (`9ns-windows-x64.zip`) turut diterbitkan.

Pada Linux, pasang pakej edisi dengan `sudo apt install ./9ns_1.5.7_amd64.deb` atau `sudo dnf install ./9ns-1.5.7.x86_64.rpm`. Pakej membekalkan aplikasi desktop (`/usr/bin/9ns`), penyelesai tanpa kepala (`/usr/libexec/9ns/9nsd`) dan dua unit systemd. Tiada apa yang didayakan atau dimulakan semasa pemasangan: cipta `/etc/9ns/config.json` daripada sampel dalam `/usr/share/9ns/config.json`, kemudian `sudo systemctl enable --now 9ns.service`. `9ns-dns.service` berasingan adalah opt-in dan mengarahkan DNS hos ke penyelesai.

Untuk prasyarat, pilihan baris perintah, pengekalan data dan nota pemulihan, rujuk [install.md](../install/install.ms.md).

## Sumbangan

9NS ialah perisian percuma dan bersumber terbuka. Sumbangan Bitcoin membantu membiayai penyelenggaraannya.

**BTC (Native SegWit / bech32)**

```
bc1qe0fg8qsc6n7ffke22qz38727e0nxnersq0en2u
```

Alamat yang sama tersedia dalam **Perihal 9NS** dan melalui butang **Derma** dalam pelayar penyelesai awam.

---

## Lesen

9NS dilesenkan di bawah GNU Affero General Public License v3.0. Rujuk [LICENSE](../../LICENSE) untuk butiran lanjut.
