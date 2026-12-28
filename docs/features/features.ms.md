# 9NS – Rujukan Ciri

[English](features.md) · [العربية](features.ar.md) · [Deutsch](features.de.md) · [Español](features.es.md) · [فارسی](features.fa.md) · [Français](features.fr.md) · [हिन्दी](features.hi.md) · [Հայերեն](features.hy.md) · [日本語](features.ja.md) · [한국어](features.ko.md) · **Bahasa Melayu** · [Русский](features.ru.md) · [Türkçe](features.tr.md) · [简体中文](features.zh_CN.md)

9NS ialah klien DNS sistem, proksi dan enjin penghalaan untuk Windows dan Linux. Ia mendengar trafik DNS sistem pada port setempat 53 dan menghala permintaan melalui hulu, kumpulan, peraturan dan integrasi keselamatan pilihan yang dikonfigurasi. Halaman ini menerangkan keupayaan utama aplikasi; lihat [README.md](../../README.md) untuk gambaran keseluruhan projek dan [install.md](../install/install.ms.md) untuk arahan pemasangan, pembaikan dan penyingkiran.

## Protokol DNS dan cap penyelesai

9NS menyokong protokol hulu ini:

- **DNS Biasa:** UDP dan TCP tradisional pada port 53, dengan kawalan sandaran dan tamat masa.
- **DNS over HTTPS (DoH):** DNS tersulit melalui HTTP/2. IP bootstrap yang boleh dikonfigurasi boleh mengelakkan kebergantungan bootstrap DNS apabila mencapai penyelesai melalui nama hos.
- **DNS over HTTPS 3 (DoH3):** DoH melalui HTTP/3. Jenis `doh3` disahkan dan disimpan, tetapi melaporkan "not implemented in this build" sehingga klien HTTP/3 tersedia; gunakan `doh` atau `doq` sehingga itu.
- **DNS over TLS (DoT):** TLS pada port TCP 853, dengan Server Name Indication (SNI) dan pengesahan kedai kepercayaan platform.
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

Tab DNS Servers dan Pools menyokong ujian hulu sebaris dan pengurusan kumpulan. Kedua-dua jadual berkongsi lajur kotak semak dengan pengepala pilih-semua triadaan, pengisihan bertip, dan lajur yang boleh diubah saiz dengan lebar serta susunan yang kekal. Pemilihan terikat pada ID perniagaan yang stabil, jadi ia kekal selepas pengisihan dan pembinaan semula. **Padam pukal** (dengan pengesahan, senarai langkau sedar-kebergantungan, dan laporan keputusan) tersedia pada kedua-dua jadual. **Uji pukal** tersedia pada jadual DNS Servers sahaja (kemajuan setiap baris, pemilihan dikekalkan, dan ringkasan yang menamakan setiap kegagalan). Ujian manual di sini, dalam penyunting pelayan, dan dalam pelayar Penyelesai Awam menghantar pertanyaan A untuk **Nama hos ujian**. Tetapkan dalam **Tetapan → DNS → Pengesahan & Diagnostik** (`test_hostname`; lalai `example.com`). Gunakan nama DNS awam tanpa noktah di hujung. **Semakan pelayan serentak** (`concurrent_server_checks`) mengehadkan bilangan semakan pelayar serentak: 10 secara lalai, boleh dikonfigurasi dari 1 hingga 64. Semakan berlebihan beratur dan bukannya dilangkau. Simpan tetapan sebelum menguji. Semakan automatik **Terpantas** masih menggunakan `example.com` dan tidak menggunakan had serentak manual.

### Pilihan EDNS setiap huluan

Setiap pelayan DNS boleh membawa tetapan EDNSnya sendiri (kunci JSON `edns`):

- **Dayakan pilihan EDNS** (`enabled`) — menghidupkan blok itu untuk huluan berkenaan.
- **Saiz muatan UDP** (`payload_size`) — 512–4096, lalai 1232.
- **Subnets klien (ECS)** (`client_subnet`) — dengan panjang awalan IPv4 0–32 (lalai 24) dan panjang awalan IPv6 0–128 (lalai 56).
- **NSID** (`nsid`) — meminta pilihan identiti pelayan.
- **Kuki** (`cookies`) — mendayakan kuki DNS.
- **Pilihan tersuai** (`options`) — senarai entri `{ "code": 1–65535, "hex": "..." }`.

Pengesahan menolak saiz muatan di luar 512–4096, panjang awalan di luar julatnya, kod pilihan di luar 1–65535, kod pilihan berulang, dan kod tersuai yang berlanggar dengan togol NSID (3), ECS (8) atau kuki (10) khusus. Saiz muatan EDNS dan pilihan mengambil bahagian dalam kunci cache balasan.

## Peraturan, fail hos dan penapisan

Enjin peraturan menilai peraturan mengikut urutan, menggunakan peraturan pertama yang sepadan. Corak menyokong wildcard seperti `*.example.com`, `*`, dan `ad*.domain.org`; dalam penyunting peraturan, pisahkan nama hos dengan koma bernoktah atau baris baharu.

Peraturan boleh dihadkan mengikut jenis pertanyaan DNS (seperti A, AAAA, PTR atau ANY). Proksi gelung balik tidak menyokong peraturan yang terikat pada antara muka rangkaian. Tindakan termasuk:

- **Process:** Hala kuiri ke hulu atau kumpulan yang dipilih.
- **Block:** Kembalikan NXDOMAIN, IP nol (`0.0.0.0` atau `::`), REFUSED, atau senyap membuang permintaan.
- **Bypass:** Selesaikan terus melalui penyesuai rangkaian sistem dan bukannya laluan proksi yang dikonfigurasi.
- **Local:** Kembalikan alamat IPv4 atau IPv6 statik yang dikonfigurasi.

Fail berformat hos dan senarai blok boleh diimport ke dalam aliran kerja peraturan.

Menyelesaikan bestari permulaan pertama mencipta peraturan **Lalai** di bahagian bawah. Pada mulanya ia sepadan dengan `*` dan menggunakan pelayan atau kumpulan lalai global. Anda boleh menyunting peraturan itu dan memilih sasaran eksplisit, tetapi tidak boleh memadam atau mengalihkannya dalam antara muka Peraturan. Peraturan baharu, termasuk yang dicipta daripada Log Kuiri, disisipkan di atasnya. Dalam JSON, bestari menyimpan `"First start wizard": true` dan menandai peraturan terakhir dengan `"is_default_rule": true`. Untuk konfigurasi yang lengkap tetapi tiada peraturan bertanda, 9NS menambah satu apabila ia memuatkan fail.

## Pengesahan DNSSEC

Untuk respons hulu selamat yang disokong, 9NS mengesahkan bit Authenticated Data (AD) dan menyemak kesahan RRSIG terhadap masa usul dan tamat tempoh. Keputusan dilaporkan sebagai **Secure**, **Insecure**, **Bogus**, atau **Indeterminate**. Balasan Bogus dikembalikan sebagai SERVFAIL untuk mengelakkan menerima respons yang gagal pengesahan.

## Privasi, DNS penyesuai, dan pemulihan

9NS mengkonfigurasi alamat DNS loopback dwi-tindanan (`127.0.0.1` dan `::1`) pada penyesuai rangkaian aktif dan mengurangkan kebocoran DNS berbilang rumah Windows dengan mengurus dasar `DisableSmartNameResolution`.

Pengawas pemulihan ranap terasing memantau proksi utama dan boleh memulihkan tetapan DNS penyesuai asal selepas penamatan tidak dijangka. Aplikasi turut menyediakan arahan pemulihan DNS eksplisit, `9ns.exe --restore-dns`.

## Pilihan dasar DNS

**Tetapan → DNS → Perlindungan DNS** mengandungi empat tetapan opt-in (semua lalai `false`). Yang pertama ialah kelakuan cache; yang tiga lagi ialah pilihan dasar khusus Windows:

- **Kosongkan cache DNS apabila konfigurasi disimpan** (`clear_dns_cache_on_change`) — mengosongkan cache balasan penyelesai desktop yang sedang berjalan dan cuba mengosongkan cache klien DNS Windows selepas konfigurasi yang berubah disimpan, diimport atau dimuat semula.
- **Tangkap paket DNS yang disuntik oleh penapis pihak ketiga** (`intercept_injected_dns`) — memaksa UDP port 53 melalui 9NS supaya penapis tidak boleh menyuntik DNS ke arah penyelesai jauh. Dikuatkuasakan oleh pemacu pengawal DNS kernel NineNsFlt pilihan.
- **Sekat DNS biasa melalui TCP dari penyelesai sistem** (`block_system_dns_tcp`) — menyekat TCP port 53 ke destinasi bukan loopback (loopback dikecualikan supaya 9NS terus berfungsi). Juga dikuatkuasakan oleh pemacu NineNsFlt.
- **Kesan portal tawanan dan pintas DNS setempat** (`captive_portal_and_local_bypass`) — nama setempat dan, semasa log masuk portal, pertanyaan DNS lain pergi ke pelayan DNS penyesuai aktif (tanpa sulitan) sehingga lima minit setiap sesi portal, tanpa menyentuh hulu yang dikonfigurasi atau cache balasan.

## Antara muka dan diagnostik

Navigasi utama ialah bar sisi boleh lipat dengan tiga destinasi: **Log**, **DNS**, dan **Tetapan**. Togol bertukar antara ikon+tajuk dan ikon sahaja, dan diingati merentas sesi. Setiap destinasi mengumpulkan kerja berkaitan di sebalik tab borang. Pintasan papan kekunci melompat terus ke tab (`Ctrl+1`–`Ctrl+6`):

| Pintasan | Destinasi | Tab |
| --- | --- | --- |
| `Ctrl+1` | Log | Log Kuiri |
| `Ctrl+2` | DNS | DNS Servers |
| `Ctrl+3` | DNS | Pools |
| `Ctrl+4` | DNS | Peraturan |
| `Ctrl+5` | Tetapan | (tab Tetapan semasa) |
| `Ctrl+6` | Log | Log Sistem |

- **[Personal DNS Servers](../dnsserver/SERVER.md):** Pasang dan urus pelayan DNS Linux melalui SSH.
- **DNS Checker:** Masukkan URL atau nama hos semasa enjin 9NS berjalan. Eksport jawapan ke CSV. Carian PTR menggunakan alamat yang dikembalikan oleh pertanyaan A dan AAAA.
- **Log → Log Kuiri:** Sejarah kuiri terhad dengan carian domain (`Ctrl+F`), penapisan status, pengisihan kependaman berangka, dan tindakan klik kanan untuk menyekat, memintas, atau memeriksa. Paparan log dan penapis status lalai boleh diubah dalam **Tetapan → Umum → Log Kuiri**.
- **Log → Log Sistem:** Cari 5,000 mesej diagnostik terkini dengan Ctrl+F, tapis mengikut tahap, dan salin entri yang sepadan. Tatal ke atas untuk menjeda penatalan automatik atau pilih **Terkini** untuk menyambung. **Kosongkan Log** hanya mengosongkan sejarah dalam memori.
- **DNS → DNS Servers:** Penyelesai hulu, sasaran lalai, dan ujian kependaman sebaris. Pemilihan kotak semak dengan pengepala pilih-semua triadaan, padam pukal (kedua-dua jadual) dan uji pukal (pelayan) dengan hasil setiap baris, serta pilihan EDNS dan DoH3 setiap pelayan. **Penyelesai Awam** membuka pelayar untuk carian, penanda aras dan import.
- **DNS → Pools:** Kumpulan pelayan DNS dengan strategi failover, pelayan terpantas, pusingan robin atau rawak. Cari ahli kumpulan mengikut nama atau protokol dan pilih atau kosongkan semua ahli sekali gus.
- **DNS → Peraturan:** Peraturan penghalaan dan penyekatan yang sepadan pertama, dengan penyusunan semula papan kekunci.
- **Tetapan:** Empat tab — *Umum* (bahasa, operasi latar belakang, pengelogan, paparan Log Kuiri), *DNS* (dikumpulkan sebagai *Pendengar & Cache*, *Integrasi Sistem*, *Perlindungan DNS*, dan *Pengesahan & Diagnostik*), *Proksi* (pemajuan setempat masuk dan proksi DNS keluar), dan *Perkhidmatan Windows*.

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

Menyahaktifkan permulaan automatik menukar perkhidmatan kepada Manual; ia tidak menghentikan perkhidmatan yang sedang berjalan atau menghalang permulaan eksplisit kemudian. Arahan mula dan henti menunggu Pengurus Kawalan Perkhidmatan mengesahkan keadaan yang diminta. Untuk pilihan komponen pemasangan dan kelakuan naik taraf perkhidmatan, lihat [install.md](../install/install.ms.md).

## Daemon penyelesai Linux dan unit systemd

Pada Linux, muatan pakej termasuk penyelesai tanpa kepala (`9nsd`) dan dua unit systemd. Tiada apa yang didayakan atau dimulakan oleh pemasangan pakej.

- **`9ns.service`** menjalankan `9nsd` sebagai pengguna tanpa hak istimewa dinamik dengan `CAP_NET_BIND_SERVICE` dan membaca `/etc/9ns/config.json` melalui kelayakan systemd. Sahkan profil dengan `9nsd --check /etc/9ns/config.json`.
- **`9ns-dns.service`** adalah opt-in dan mengarahkan DNS hos ke penyelesai dengan menulis `/etc/9ns/dns-override.conf`. Ia enggan menyentuh fail yang tidak diciptanya; hentikan ia untuk memulihkan kelakuan penyelesai sebelumnya.

Aplikasi desktop menulis konfigurasi pratontonnya sendiri ke `~/.config/9ns/config.json` dan mendengar pada port 1053, jadi ia tidak pernah berkonflik dengan perkhidmatan. Hanya `system_dns: true` dalam profil perkhidmatan meminta penghalaan sistem.

## Pemacu pengawal DNS kernel pilihan

Pemacu callout Windows Filtering Platform NineNsFlt menyekat trafik DNS (UDP/TCP port 53) ke alamat bukan loopback, menguatkuasakan penyelesaian DNS melalui 9NS pada tahap kernel. Ia disertakan dalam pakej mudah alih dan pemasang natif, tetapi adalah pilihan. Ia dipasang sebagai perkhidmatan kernel yang bergantung pada Base Filtering Engine (BFE).

Pemacu ditandatangani ujian secara lalai. Gunakannya hanya pada mesin ujian dengan mod tandatangan ujian didayakan dan percayakan sijil yang digunakan untuk menandatangani pakej, atau gunakan sijil tandatangan kod yang dipercayai. Semasa pengawal aktif, ia turut menyekat trafik hulu DNS biasa 9NS sendiri; gunakan hulu tersulit seperti DoH, DoT, DoQ, ODoH, atau DNSCrypt sebagai gantinya.

## Proksi pemajuan setempat

Proksi pemajuan setempat pilihan menerima **SOCKS5**, **SOCKS4/4a**, dan **HTTP CONNECT** pada satu port TCP pengesanan automatik. Ia hanya mendengar pada loopback (`127.0.0.1` dan, apabila tersedia, `::1`), dinyahaktifkan secara lalai, dan berfungsi dalam mod GUI dan perkhidmatan. Port lalai ialah `1080`; tetapan berkuat kuasa pada permulaan enjin berikutnya. Port proksi yang diduduki dilog tanpa menghentikan DNS.

Gunakan penyelesaian nama hos jauh SOCKS5 (sering dipanggil `socks5h`) atau SOCKS4a untuk menghantar nama hos melalui 9NS dan bukannya klien menyelesaikannya sendiri. Carian ini mengikut peraturan DNS, cache, kumpulan, dan saluran paip DNSSEC biasa dan muncul dalam Query Log. Peraturan Block menolak sambungan; peraturan Local menggunakan alamat statik yang dikonfigurasi. Peraturan Bypass tidak memintas penyelesaian DNS untuk sasaran pemajuan, dan alamat berangka tidak boleh memulihkan nama hos yang telah diselesaikan oleh klien.

Pengesahan nama pengguna/kata laluan pilihan menyokong SOCKS5 dan HTTP Basic; kedua-dua kelayakan mesti dikonfigurasi bersama. SOCKS4/4a ditolak apabila pengesahan didayakan. Kelayakan disimpan dalam fail konfigurasi terlindung tetapi tidak disulitkan secara berasingan. Proksi menyokong terowong TCP CONNECT dan, apabila **Juga majukan permintaan HTTP biasa** didayakan (lalai, `allow_plain_http`), pemajuan HTTP biasa bentuk mutlak. Ia tidak menyokong SOCKS BIND atau UDP ASSOCIATE. Sambungan dihadkan pada 128 dengan tamat masa melahu geganti 120 saat.

## Proksi hulu DNS keluar

Blok konfigurasi `upstream_proxy` berasingan menghala **pengangkutan hulu DNS** yang disokong melalui proksi HTTP CONNECT atau SOCKS5. Ia tidak menghala sambungan aplikasi yang diterima oleh proksi pemajuan setempat melalui proksi keluar.

Port `0` memilih `1080` untuk SOCKS5 atau `8080` untuk HTTP. DoH dan ODoH menggunakan WinHTTP dan memerlukan proksi HTTP, bukan SOCKS5; penyematan IP bootstrap dilangkau kerana proksi mencapai destinasi. DNS biasa menggunakan TCP apabila diproksi, dan DoT menggunakan terowong. Gabungan tidak disokong ditolak dan bukannya senyap beralih kepada DNS terus, dan kegagalan kuiri DNS tidak mencetuskan sandaran sambungan terus. Nama hos proksi itu sendiri mungkin diselesaikan oleh sistem di luar terowong. Hulu DoQ dan DNSCrypt tidak disokong dengan proksi hulu.

## Konfigurasi

Pada Windows, konfigurasi disimpan dalam `%ProgramData%\9NS\config.json`. Pada Linux, profil perkhidmatan berada di `/etc/9ns/config.json` dan pratonton desktop di `~/.config/9ns/config.json`. Blok `forward_proxy` dan `upstream_proxy` pilihan dinyahaktifkan secara lalai; mengabaikannya mengekalkan kelakuan DNS sahaja. Lihat [`src/config/config.example.json`](../../src/config/config.example.json) untuk contoh lengkap.
