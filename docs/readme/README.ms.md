<div align="center">

<img src="../../src/resources/9ns-mark.svg" alt="9NS" width="128" height="128">

# 9NS

**Klien DNS sistem lanjutan untuk Windows**

[English](../../README.md) · [العربية](README.ar.md) · [Deutsch](README.de.md) · [Español](README.es.md) · [فارسی](README.fa.md) · [Français](README.fr.md) · [हिन्दी](README.hi.md) · [Հայերեն](README.hy.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · **Bahasa Melayu** · [Русский](README.ru.md) · [Türkçe](README.tr.md) · [简体中文](README.zh_CN.md)

</div>

## Gambaran keseluruhan

**9NS** ialah klien, proksi dan enjin penghalaan DNS untuk Windows 10 dan 11 (x64). Aplikasi ini menerima pertanyaan DNS sistem pada port setempat 53 dan menghalakannya ke pelayan huluan atau kumpulan pelayan mengikut peraturan penapisan dan tetapan penyulitan anda.

Rujuk [install.md](../install/install.ms.md) untuk pemasangan, naik taraf, pemasangan tanpa pengawasan, pembaikan dan penyingkiran.

## Ciri

- Gunakan DNS yang disulitkan melalui DoH, DoT, DoQ, DNSCrypt atau ODoH. DNS biasa juga tersedia.
- Pilih pelayan dan kumpulan mengikut masa respons, secara bergilir atau secara rawak, atau beralih ke pelayan sandaran apabila berlaku kegagalan.
- Halakan atau sekat domain mengikut corak dan jenis pertanyaan. Import fail hosts dan senarai sekatan.
- Sahkan respons pelayan dengan DNSSEC dan lihat sama ada hasilnya selamat, tidak selamat, tidak sah atau tidak dapat ditentukan.
- Gunakan gelung balik IPv4 dan IPv6 serta kurangkan kebocoran DNS pada sistem dengan beberapa antara muka rangkaian. Proses pemantau boleh memulihkan tetapan DNS penyesuai selepas aplikasi terhenti secara tiba-tiba.
- Cari dan tapis sejarah pertanyaan secara langsung, periksa paket mentah dan paket yang dinyahkod serta semak kependaman.
- Cari, isih dan tapis pelayan penyelesai DNS dan geganti awam serta bandingkan masa respons. Senarai yang diimport menggantikan katalog yang dipaparkan sehingga kemas kini seterusnya daripada web.
- Anda boleh menjalankan perkhidmatan latar Windows, mengaktifkan pemacu perlindungan DNS pada peringkat kernel atau menyediakan proksi pemajuan SOCKS/HTTP CONNECT yang hanya menerima sambungan melalui gelung balik.

Rujuk [features.md](../features/features.md) untuk butiran protokol, alat antara muka, import senarai dan had proksi.

## Keperluan

- Windows 10 atau 11 (x64).
- Hak pentadbir untuk mengurus DNS setempat dan tetapan penyesuai rangkaian.
- Pemacu kernel pilihan memerlukan Windows Driver Kit dan sijil tandatangan yang dipercayai atau konfigurasi tandatangan ujian.

## Pembinaan

Pasang CMake, Ninja, Qt 6.12.1, GCC 16.2.x, C++26, OpenSSL, libsodium, nlohmann-json. Jalankan arahan berikut dari direktori akar projek dalam shell MSYS2 UCRT64.

```bash
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR="$(cygpath -m "$MSYSTEM_PREFIX")"
cmake --build build-win
```

Pada Linux, skrip [scripts/setup-mxe-cross.sh](../../scripts/setup-mxe-cross.sh) membina kebergantungan Qt dengan MXE, mengkompil silang aplikasi dan ujian untuk Windows serta menjalankan CTest melalui Wine. Rujuk [CONTRIBUTING.md](../../CONTRIBUTING.md) untuk pembinaan, ujian dan pembungkusan.

## Konfigurasi

Konfigurasi disimpan di `%ProgramData%\9NS\config.json`. Contoh lengkap yang merangkumi tetapan proksi pilihan tersedia dalam [src/config/config.example.json](../../src/config/config.example.json).

Bestari permulaan menyimpan konfigurasi sebelum bertanya sama ada enjin DNS patut dimulakan. Ia menambah peraturan lalai yang boleh disunting dan kekal di hujung senarai. Dalam tetapan DNS, anda boleh menentukan nama hos untuk ujian manual dan bilangan pelayan yang diuji serentak.

Pelayar menyegerakkan senarainya dengan repositori rasmi penyelesai dan geganti awam [DNSCrypt](https://github.com/DNSCrypt/dnscrypt-resolvers). Anda boleh mengimport fail Markdown (`.md` atau `.markdown`), CSV dan TXT sehingga 8 MiB. Setiap rekod mesti mengandungi cap `sdns://` yang sah.

## Pemasangan dan penyingkiran

Bestari pemasangan dan pemasang baris perintah menyokong pemasangan, naik taraf, pembaikan dan penyingkiran. Rujuk [install.md](../install/install.ms.md) untuk prasyarat, pilihan baris perintah, pengekalan data dan pemulihan.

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
