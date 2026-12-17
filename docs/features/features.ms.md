# 9NS – Rujukan Ciri

[English](features.md) · [العربية](features.ar.md) · [Deutsch](features.de.md) · [Español](features.es.md) · [فارسی](features.fa.md) · [Français](features.fr.md) · [हिन्दी](features.hi.md) · [Հայերեն](features.hy.md) · [日本語](features.ja.md) · [한국어](features.ko.md) · **Bahasa Melayu** · [Русский](features.ru.md) · [Türkçe](features.tr.md) · [简体中文](features.zh_CN.md)

9NS ialah klien DNS sistem Windows, proksi dan enjin penghalaan. Ia mendengar trafik DNS sistem pada port setempat 53 dan menghala permintaan melalui hulu yang dikonfigurasi, kumpulan, peraturan dan integrasi keselamatan pilihan. Halaman ini menerangkan keupayaan utama aplikasi; lihat [README.md](../../README.md) untuk gambaran keseluruhan projek dan [install.md](../install/install.md) untuk arahan pemasangan, pembaikan dan pengalihan keluar.

## Protokol DNS dan cap penyelesai

9NS menyokong protokol hulu ini:

- **DNS Biasa:** UDP dan TCP tradisional pada port 53, dengan kawalan sandaran dan tamat masa.
- **DNS over HTTPS (DoH):** DNS tersulit melalui HTTP/2. IP bootstrap yang boleh dikonfigurasi boleh mengelakkan kebergantungan bootstrap DNS apabila mencapai penyelesai melalui nama hos.
- **DNS over TLS (DoT):** TLS pada port TCP 853, dengan Server Name Indication (SNI) dan pengesahan Windows Root Certificate Store.
- **DNSCrypt v2:** DNS yang disahkan dan disulitkan menggunakan DNSCrypt v2.
- **DNSCrypt Anonim:** Penghalaan DNSCrypt dua lompatan melalui geganti. Cap DNS menggunakan pengecam protokol `0x81`.
- **Oblivious DoH (ODoH):** Kuiri yang disulitkan HPKE dihantar melalui geganti ODoH supaya sasaran dan geganti membahagi pengetahuan tentang klien dan kuiri. Cap menggunakan pengecam `0x85`; operasi terus ke sasaran turut disokong apabila dikonfigurasi.
- **DNS over QUIC (DoQ):** Aliran QUIC melalui UDP port 853, menggunakan TLS 1.3 dan ALPN `doq`.

Cap DNS (`sdns://`) boleh diimport dan dinyahkod merentas protokol tersulit yang disokong. Maklumat protokol penyelesai diperoleh daripada cap.

## Hulu, kumpulan dan pengimbangan

Konfigurasikan pelayan hulu individu, kumpulkannya ke dalam kumpulan, dan pilih sasaran lalai. Strategi kumpulan termasuk:

- **Failover:** Cuba pelayan mengikut urutan keutamaan, beralih kepada pelayan lain apabila satu gagal.
- **Terpantas:** Utamakan pelayan dengan kependaman pergi balik terukur terendah.
- **Pusingan robin:** Agihkan permintaan secara sekata antara ahli yang sihat.
- **Rawak:** Pilih secara rawak antara ahli kumpulan aktif.

Antara muka Servers & Pools menyokong ujian hulu sebaris dan pengurusan kumpulan.

Ujian manual menghantar pertanyaan A untuk `test_hostname` (lalai: `example.com`). Gunakan nama hos awam tanpa noktah di hujung. Dalam pelayar penyelesai awam, `concurrent_server_checks` mengehadkan ujian serentak (lalai 10, julat 1–64); ujian lain menunggu giliran. Simpan tetapan DNS sebelum menguji. Tetapan ini tidak mengubah ujian automatik bagi kumpulan yang memilih pelayan terpantas.

## Peraturan, fail hos dan penapisan

Enjin peraturan menilai peraturan mengikut urutan, menggunakan peraturan pertama yang sepadan. Corak menyokong wildcard seperti `*.example.com`, `*`, dan `ad*.domain.org`; dalam penyunting peraturan, pisahkan nama hos dengan koma bernoktah atau baris baharu.

Bestari permulaan menambah peraturan lalai yang boleh disunting. Pada mulanya peraturan ini sepadan dengan `*` dan menggunakan pelayan atau kumpulan lalai. Peraturan ini tidak boleh dialihkan atau dipadam melalui antara muka; peraturan baharu dimasukkan di atasnya.

Peraturan boleh dihadkan mengikut jenis pertanyaan DNS (seperti A, AAAA, PTR atau ANY). Proksi gelung balik tidak menyokong peraturan yang terikat pada antara muka rangkaian. Tindakan termasuk:

- **Process:** Hala kuiri ke hulu atau kumpulan yang dipilih.
- **Block:** Kembalikan NXDOMAIN, IP nol (`0.0.0.0` atau `::`), REFUSED, atau senyap membuang permintaan.
- **Bypass:** Selesaikan terus melalui penyesuai rangkaian sistem dan bukannya laluan proksi yang dikonfigurasi.
- **Local:** Kembalikan alamat IPv4 atau IPv6 statik yang dikonfigurasi.

Fail berformat hos dan senarai blok boleh diimport ke dalam aliran kerja peraturan.

## Pengesahan DNSSEC

Untuk respons hulu selamat yang disokong, 9NS mengesahkan bit Authenticated Data (AD) dan menyemak kesahan RRSIG terhadap masa usul dan tamat tempoh. Keputusan dilaporkan sebagai **Secure**, **Insecure**, **Bogus**, atau **Indeterminate**. Balasan Bogus dikembalikan sebagai SERVFAIL untuk mengelakkan menerima respons yang gagal pengesahan.

## Privasi, DNS penyesuai, dan pemulihan

9NS mengkonfigurasi alamat DNS loopback dwi-tindanan (`127.0.0.1` dan `::1`) pada penyesuai rangkaian aktif dan mengurangkan kebocoran DNS berbilang rumah Windows dengan mengurus dasar `DisableSmartNameResolution`.

Pengawas pemulihan ranap terasing memantau proksi utama dan boleh memulihkan tetapan DNS penyesuai asal selepas penamatan tidak dijangka. Aplikasi turut menyediakan arahan pemulihan DNS eksplisit, `9ns.exe --restore-dns`.

## Antara muka dan diagnostik

Aplikasi menyediakan paparan utama ini melalui bar sisi (`Ctrl+1`–`Ctrl+5`):

- **Log Kuiri (Query Log):** Sejarah kuiri terhad dengan carian domain (`Ctrl+F`), penapisan status, pengisihan kependaman berangka, dan tindakan klik kanan untuk menyekat, memintas, atau memeriksa. Paparan log dan penapis status lalai boleh diubah dalam **Tetapan → Umum → Log Kuiri**.
- **Servers & Pools:** Pelayan hulu, kumpulan, sasaran lalai, dan ujian kependaman sebaris. Cari ahli kumpulan mengikut nama atau protokol dan pilih atau kosongkan semua ahli sekali gus. Pemilihan kotak semak dengan pengepala pilih-semua triadaan, pemadaman dan ujian pukal dengan hasil setiap baris, serta pilihan EDNS/HTTP/3 setiap pelayan.
- **Peraturan (Rules):** Peraturan penghalaan dan penyekatan yang sepadan pertama, dengan penyusunan semula papan kekunci.
- **Tetapan (Settings):** Pilihan pendengar dan cache, keselamatan, operasi latar belakang, pengelogan, dan tetapan proksi pemajuan setempat pilihan.
- **Log:** Cari 5,000 mesej diagnostik terkini dengan Ctrl+F, tapis mengikut tahap, dan salin entri yang sepadan. Tatal ke atas untuk menjeda penatalan automatik atau pilih **Terkini** untuk menyambung. **Kosongkan Log** hanya mengosongkan sejarah dalam memori.

Bar status menunjukkan jumlah kuiri langsung, kuiri disekat, kuiri sesaat, dan kadar hit cache.

Pemeriksa Kuiri DNS memisahkan ringkasan peristiwa, permintaan, dan respons. Ia menunjukkan medan yang dinyahkod—termasuk sasaran CNAME, keutamaan dan pertukaran MX, dan keutamaan, berat, port, dan sasaran SRV—bersebelahan data heks mentah. Bahagian paket yang hilang dan rosak dikenal pasti secara eksplisit. Pengguna boleh mencari medan yang dinyahkod dan menapis baris heks, ASCII, dan offset paket; penapisan heks dinyahbounce dan menyerlahkan padanan pertama pada setiap baris yang kelihatan.

## Pelayar penyelesai awam dan geganti

Pelayar menyelaraskan dengan [repositori penyelesai DNSCrypt](https://github.com/DNSCrypt/dnscrypt-resolvers) rasmi, termasuk penyelesai awam, geganti, pelayan ODoH, dan geganti ODoH. Ia menyokong carian mengikut nama, negara, dan protokol; penapis keupayaan untuk DNSSEC, tiada log, dan tiada penapisan; dan penanda aras RTT langsung. Klik baris atau kotak semaknya untuk memilihnya, atau gunakan klik Ctrl/Shift untuk memilih berbilang baris. Kependaman diisih mengikut angka secara lalai dan ditunjukkan dengan warna berasaskan ambang.

Pengguna boleh mengimport senarai penyelesai atau geganti daripada fail Markdown (`.md` atau `.markdown`), CSV, dan TXT sehingga 8 MiB. Import menggantikan katalog yang dipaparkan pada masa ini; **Refresh from Web** memulihkan senarai repositori terbina dalam. Item dengan cap rosak ditandakan **Invalid** dalam pelayar, dan mengimport cap tidak sah ke dalam konfigurasi penyelesai ditolak. Cap geganti tidak diterima sebagai hulu penyelesai kendiri. Pelayar turut menyokong import pelayan satu klik dan penjanaan kumpulan pelayan.

Pengimport menerima sambungan tanpa mengira kes, dengan atau tanpa titik utama, dan membuang tanda susunan bait UTF-8 utama. Entri Markdown menggunakan tajuk `##` dan cap pada barisnya sendiri. CSV mengenal pasti nama tajuk ternormalisasi (kes, ruang, garis bawah, dan tanda hubung diabaikan), termasuk `stamp` dan alias seperti `sdns` atau `resolverstamp`; baris tanpa tajuk turut diterima apabila sesuatu medan bermula dengan `sdns://`. Medan CSV yang dipetik boleh mengandungi koma, tanda petik berganda, dan pemisah baris. Medan keupayaan pilihan dan penerangan boleh menyediakan bendera DNSSEC, tanpa log, dan tidak menapis. Fail TXT mengabaikan baris kosong dan baris yang bermula dengan `#` atau `//`; cap boleh muncul dengan sendiri atau selepas nama entri. Fail TXT yang mengandungi tajuk Markdown `##` dihurai sebagai Markdown.

Kegagalan baca dan hurai menggunakan nilai `ListErrorCode` stabil dan bukannya memerlukan UI memadankan teks diagnostik Inggeris. Kod membezakan had saiz 8 MiB, input kosong, kegagalan baca, bacaan yang tidak membuat kemajuan, medan CSV dipetik yang tidak berakhir, tiada entri, dan sambungan tidak disokong. UI menyetempatkan keadaan yang diketahui ini dan mengekalkan butiran baca yang disediakan OS sebagai teks tambahan. Kegagalan buka fail daripada `QFile::open()` masih memaparkan `errorString()` Qt secara terus; ia belum lagi dikelaskan melalui enum ini.

## Perkhidmatan latar belakang Windows

9NS boleh berjalan sebagai perkhidmatan latar belakang Windows apabila tiada pengguna log masuk. Arahan perkhidmatan termasuk:

```cmd
9ns.exe --install-service
9ns.exe --uninstall-service
9ns.exe --start-service
9ns.exe --stop-service
9ns.exe --enable-service-autostart
9ns.exe --disable-service-autostart
9ns.exe --service
```

Menyahaktifkan permulaan automatik menukar perkhidmatan kepada Manual; ia tidak menghentikan perkhidmatan yang sedang berjalan atau menghalang permulaan eksplisit kemudian. Arahan mula dan henti menunggu Pengurus Kawalan Perkhidmatan mengesahkan keadaan yang diminta. Untuk pilihan komponen pemasangan dan kelakuan naik taraf perkhidmatan, lihat [install.md](../install/install.md).

## Pemacu pengawal DNS kernel pilihan

Pemacu callout Windows Filtering Platform NineNsFlt menyekat trafik DNS (UDP/TCP port 53) ke alamat bukan loopback, menguatkuasakan penyelesaian DNS melalui 9NS pada tahap kernel. Ia disertakan dalam pakej mudah alih dan pemasang natif, tetapi adalah pilihan. Ia dipasang sebagai perkhidmatan kernel yang bergantung pada Base Filtering Engine (BFE).

Pemacu ditandatangani ujian secara lalai. Gunakannya hanya pada mesin ujian dengan mod tandatangan ujian didayakan dan percayakan sijil yang digunakan untuk menandatangani pakej, atau gunakan sijil tandatangan kod yang dipercayai. Semasa pengawal aktif, ia turut menyekat trafik hulu DNS biasa 9NS sendiri; gunakan hulu tersulit seperti DoH, DoT, DoQ, ODoH, atau DNSCrypt sebagai gantinya.

## Proksi pemajuan setempat

Proksi pemajuan setempat pilihan menerima **SOCKS5**, **SOCKS4/4a**, dan **HTTP CONNECT** pada satu port TCP pengesanan automatik. Ia hanya mendengar pada loopback (`127.0.0.1` dan, apabila tersedia, `::1`), dinyahaktifkan secara lalai, dan berfungsi dalam mod GUI dan perkhidmatan. Port lalai ialah `1080`; tetapan berkuat kuasa pada permulaan enjin berikutnya. Port proksi yang diduduki dilog tanpa menghentikan DNS.

Gunakan penyelesaian nama hos jauh SOCKS5 (sering dipanggil `socks5h`) atau SOCKS4a untuk menghantar nama hos melalui 9NS dan bukannya klien menyelesaikannya sendiri. Carian ini mengikut peraturan DNS, cache, kumpulan, dan saluran paip DNSSEC biasa dan muncul dalam Query Log. Peraturan Block menolak sambungan; peraturan Local menggunakan alamat statik yang dikonfigurasi. Peraturan Bypass tidak memintas penyelesaian DNS untuk sasaran pemajuan, dan alamat berangka tidak boleh memulihkan nama hos yang telah diselesaikan oleh klien.

Pengesahan nama pengguna/kata laluan pilihan menyokong SOCKS5 dan HTTP Basic; kedua-dua kelayakan mesti dikonfigurasi bersama. SOCKS4/4a ditolak apabila pengesahan didayakan. Kelayakan disimpan dalam fail konfigurasi terlindung tetapi tidak disulitkan secara berasingan. Proksi menyokong TCP CONNECT sahaja—bukan SOCKS BIND, UDP ASSOCIATE, atau pemajuan HTTP biasa. Sambungan dihadkan pada 128 dengan tamat masa melahu geganti 120 saat.

## Proksi hulu DNS keluar

Blok konfigurasi `upstream_proxy` berasingan menghala **pengangkutan hulu DNS** yang disokong melalui proksi HTTP CONNECT atau SOCKS5. Ia tidak menghala sambungan aplikasi yang diterima oleh proksi pemajuan setempat melalui proksi keluar.

Port `0` memilih `1080` untuk SOCKS5 atau `8080` untuk HTTP. DoH dan ODoH menggunakan WinHTTP dan memerlukan proksi HTTP, bukan SOCKS5; penyematan IP bootstrap dilangkau kerana proksi mencapai destinasi. DNS biasa menggunakan TCP apabila diproksi, dan DoT menggunakan terowong. Gabungan tidak disokong ditolak dan bukannya senyap beralih kepada DNS terus, dan kegagalan kuiri DNS tidak mencetuskan sandaran sambungan terus. Nama hos proksi itu sendiri mungkin diselesaikan oleh sistem di luar terowong. Hulu DoQ dan DNSCrypt tidak disokong dengan proksi hulu.

## Konfigurasi

Konfigurasi disimpan dalam `%ProgramData%\9NS\config.json`. Blok `forward_proxy` dan `upstream_proxy` pilihan dinyahaktifkan secara lalai; mengabaikannya mengekalkan kelakuan DNS sahaja. Lihat [`src/config/config.example.json`](../../src/config/config.example.json) untuk contoh lengkap.
