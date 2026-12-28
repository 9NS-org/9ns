# 9NS – Özellik Başvurusu

[English](features.md) · [العربية](features.ar.md) · [Deutsch](features.de.md) · [Español](features.es.md) · [فارسی](features.fa.md) · [Français](features.fr.md) · [हिन्दी](features.hi.md) · [Հայերեն](features.hy.md) · [日本語](features.ja.md) · [한국어](features.ko.md) · [Bahasa Melayu](features.ms.md) · [Русский](features.ru.md) · **Türkçe** · [简体中文](features.zh_CN.md)

9NS, Windows ve Linux için bir sistem DNS istemcisi, vekil sunucusu ve yönlendirme motorudur. Yerel 53 numaralı portta sistem DNS trafiğini dinler ve istekleri yapılandırılmış üst akışlar, havuzlar, kurallar ve isteğe bağlı güvenlik entegrasyonları üzerinden yönlendirir. Bu sayfa uygulamanın temel yeteneklerini açıklar; proje genel bakışı için [README.md](../readme/README.tr.md), kurulum, onarım ve kaldırma talimatları için [install.md](../install/install.tr.md) belgesine bakın.

## DNS protokolleri ve çözümleyici damgaları

9NS şu üst akış protokollerini destekler:

- **Düz DNS:** 53 numaralı portta geleneksel UDP ve TCP, yedekleme ve zaman aşımı denetimleriyle.
- **DNS over HTTPS (DoH):** HTTP/2 üzerinden şifreli DNS. Yapılandırılabilir önyükleme IP'leri, bir çözümleyiciye ana bilgisayar adı ile ulaşırken DNS önyükleme bağımlılığından kaçınabilir.
- **DNS over HTTPS 3 (DoH3):** HTTP/3 üzerinden DoH. `doh3` türü doğrulanır ve kaydedilir, ancak bir HTTP/3 istemcisi gelene kadar "bu derlemede uygulanmadı" uyarısı verir; o zamana kadar `doh` veya `doq` kullanın.
- **DNS over TLS (DoT):** TCP 853 numaralı portta TLS, Server Name Indication (SNI) ve platform güven deposu doğrulaması ile.
- **DNSCrypt v2:** DNSCrypt v2 ile kimlik doğrulanmış, şifreli DNS.
- **Anonimleştirilmiş DNSCrypt:** Aktarıcılar üzerinden iki atlamalı DNSCrypt yönlendirmesi. DNS damgaları `0x81` protokol tanımlayıcısını kullanır.
- **Oblivious DoH (ODoH):** HPKE ile şifreli sorgular, hedef ve aktarıcının istemci ve sorgu hakkındaki bilgiyi bölmesi için ODoH aktarıcıları üzerinden gönderilir. Damgalar `0x85` tanımlayıcısını kullanır; yapılandırıldığında hedefe doğrudan çalışma da desteklenir.
- **DNS over QUIC (DoQ):** UDP 853 numaralı portta QUIC akışları, TLS 1.3 ve ALPN `doq` ile.

DNS damgaları (`sdns://`) desteklenen şifreli protokoller arasında içe aktarılabilir ve çözülebilir. Çözümleyici protokol bilgisi damgadan türetilir.

## Üst akışlar, havuzlar ve dengeleme

Bireysel üst akış sunucularını yapılandırın, bunları havuzlarda gruplandırın ve varsayılan hedefi seçin. Havuz stratejileri şunları içerir:

- **Failover:** Sunucuları öncelik sırasına göre deneyin, biri başarısız olduğunda başka bir sunucuya geçin.
- **En hızlı:** Ölçülen en düşük gidiş dönüş gecikmesine sahip sunucuyu tercih edin.
- **Sıralı döngü:** İstekleri sağlıklı üyeler arasında eşit dağıtın.
- **Rastgele:** Aktif havuz üyeleri arasından rastgele seçin.

DNS Sunucuları ve Havuzlar sekmeleri satır içi üst akış testlerini ve havuz yönetimini destekler. Her iki tablo da üç durumlu tümünü seç başlıklı onay kutusu sütununu, tip bazlı sıralamayı ve kalıcı sütun genişlikleri ve sırası olan yeniden boyutlandırılabilir sütunları paylaşır. Seçim, kararlı iş kimliklerine bağlıdır; bu yüzden sıralama ve yeniden oluşturmada korunur. Toplu **Sil** (onay, bağımlılık farkındalıklı atlama listesi ve sonuç raporu ile) her iki tabloda da vardır. Toplu **Test** yalnızca DNS Sunucuları tablosunda vardır (satır başına ilerleme, korunan seçim ve her hatayı adlandıran bir özet). Buradaki, sunucu düzenleyicisindeki ve Genel Çözümleyiciler tarayıcısındaki elle testler **Test ana bilgisayar adı** için A sorgusu gönderir. Bunu **Ayarlar → DNS → Doğrulama ve Tanılama** bölümünde ayarlayın (`test_hostname`; varsayılan `example.com`). Sonda nokta içermeyen herkese açık bir DNS adı kullanın. **Eşzamanlı sunucu kontrolleri** (`concurrent_server_checks`) aynı anda kaç tarayıcı denetiminin çalışacağını sınırlar: varsayılan 10, 1–64 arasında yapılandırılabilir. Ek kontroller atlanmak yerine sıraya girer. Testten önce ayarları kaydedin. Otomatik **En hızlı** havuz kontrolleri yine `example.com` kullanır ve elle eşzamanlılık sınırını uygulamaz.

### Üst akış başına EDNS seçenekleri

Her DNS sunucusu kendi EDNS ayarlarını taşıyabilir (JSON anahtarı `edns`):

- **EDNS seçeneklerini etkinleştir** (`enabled`) — o üst akış için bloğu açar.
- **UDP yük boyutu** (`payload_size`) — 512–4096, varsayılan 1232.
- **İstemci alt ağı (ECS)** (`client_subnet`) — IPv4 önek uzunluğu 0–32 (varsayılan 24) ve IPv6 önek uzunluğu 0–128 (varsayılan 56) ile.
- **NSID** (`nsid`) — sunucu kimlik seçeneğini ister.
- **Çerezler** (`cookies`) — DNS çerezlerini etkinleştirir.
- **Özel seçenekler** (`options`) — `{ "code": 1–65535, "hex": "..." }` girdilerinin bir listesi.

Doğrulama, 512–4096 dışında yük boyutlarını, aralık dışı önek uzunluklarını, 1–65535 dışında seçenek kodlarını, yinelenen seçenek kodlarını ve ayrılmış NSID (3), ECS (8) veya çerez (10) anahtarlarıyla çakışan özel kodları reddeder. EDNS yük boyutu ve seçenekleri yanıt önbelleği anahtarında yer alır.

## Kurallar, hosts dosyaları ve filtreleme

Kural motoru kuralları sırayla değerlendirir ve ilk eşleşen kuralı kullanır. Desenler `*.example.com`, `*` ve `ad*.domain.org` gibi joker karakterleri destekler; kural düzenleyicisinde ana bilgisayar adlarını noktalı virgül veya yeni satırlarla ayırın.

Kurallar DNS sorgu türüne (A, AAAA, PTR veya ANY gibi) göre kısıtlanabilir. Geri döngü proxy'si ağ arabirimine bağlı kuralları desteklemez. Eylemler şunları içerir:

- **Process:** Sorguyu seçili bir üst akışa veya havuza yönlendirin.
- **Block:** NXDOMAIN, boş bir IP (`0.0.0.0` veya `::`), REFUSED döndürün veya isteği sessizce düşürün.
- **Bypass:** Yapılandırılmış vekil yolu yerine sistem ağ bağdaştırıcısı üzerinden doğrudan çözümleyin.
- **Local:** Yapılandırılmış bir statik IPv4 veya IPv6 adresi döndürün.

Hosts biçimli dosyalar ve engelleme listeleri kural iş akışına içe aktarılabilir.

İlk çalıştırma sihirbazını tamamlamak altta bir **Default** kuralı oluşturur. Başlangıçta `*` ile eşleşir ve genel varsayılan sunucuyu veya havuzu kullanır. Kuralı düzenleyebilir ve açık bir hedef seçebilirsiniz, ancak Kurallar arayüzünde silemez veya taşıyamazsınız. Sorgu Günlüğü'nden oluşturulanlar dahil yeni kurallar onun üstüne eklenir. JSON'da sihirbaz `"First start wizard": true` kaydeder ve son kuralı `"is_default_rule": true` ile işaretler. İşaretli kuralı olmayan tamamlanmış bir yapılandırma için 9NS dosyayı yüklerken bir tane ekler.

## DNSSEC doğrulaması

Desteklenen güvenli üst akış yanıtları için 9NS, Authenticated Data (AD) bitini doğrular ve RRSIG geçerliliğini başlangıç ve bitiş zamanlarına göre denetler. Sonuçlar **Secure**, **Insecure**, **Bogus** veya **Indeterminate** olarak bildirilir. Bogus yanıtlar, doğrulamada başarısız olan yanıtları kabul etmekten kaçınmak için SERVFAIL olarak döndürülür.

## Gizlilik, bağdaştırıcı DNS'i ve kurtarma

9NS, aktif ağ bağdaştırıcılarında çift yığınlı loopback DNS adresleri (`127.0.0.1` ve `::1`) yapılandırır ve `DisableSmartNameResolution` ilkesini yöneterek Windows çok konumlu DNS sızıntılarını azaltır.

İzole bir çökme kurtarma bekçisi ana vekil sunucuyu izler ve beklenmeyen bir sonlandırmadan sonra özgün bağdaştırıcı DNS ayarlarını geri yükleyebilir. Uygulama ayrıca açık bir DNS geri yükleme komutu sunar: `9ns.exe --restore-dns`.

## DNS ilke seçenekleri

**Ayarlar → DNS → DNS Koruması** dört isteğe bağlı ayar içerir (hepsi varsayılan olarak `false`). İlki önbellek davranışıdır; diğer üçü yalnızca Windows'a özgü ilke seçenekleridir:

- **Yapılandırma kaydedildiğinde DNS önbelleğini temizle** (`clear_dns_cache_on_change`) — değişen bir yapılandırma kaydedildiğinde, içe aktarıldığında veya yeniden yüklendiğinde çalışan masaüstü çözümleyicisinin yanıt önbelleğini temizler ve Windows DNS istemcisi önbelleğini temizlemeye çalışır.
- **Üçüncü taraf filtrelerin enjekte ettiği DNS paketlerini yakala** (`intercept_injected_dns`) — filtrelerin uzak çözümleyicilere DNS enjekte edememesi için UDP 53 numaralı portu 9NS üzerinden zorlar. İsteğe bağlı NineNsFlt çekirdek DNS koruma sürücüsü tarafından uygulanır.
- **Sistem çözümleyicisinden düz TCP DNS'i engelle** (`block_system_dns_tcp`) — loopback olmayan hedeflere TCP 53 numaralı portu engeller (loopback hariçtir, böylece 9NS çalışmaya devam eder). NineNsFlt sürücüsü tarafından da uygulanır.
- **Tutsak portalları algıla ve yerel DNS'i atla** (`captive_portal_and_local_bypass`) — yerel adlar ve portal oturum açma sırasında diğer DNS sorguları, portal oturumu başına beş dakikaya kadar, yapılandırılmış üst akışlara veya yanıt önbelleğine dokunulmadan, aktif bağdaştırıcının (şifrelenmemiş) DNS sunucusuna gider.

## Arayüz ve tanılama

Birincil gezinme üç hedefi olan katlanabilir bir kenar çubuğudur: **Logs**, **DNS** ve **Settings**. Geçiş düğmesi simge+başlık ve yalnızca simge arasında geçiş yapar ve oturumlar arasında hatırlanır. Her hedef ilgili çalışmaları form sekmeleri altında gruplar. Klavye kısayolları doğrudan bir sekmeye atlar (`Ctrl+1`–`Ctrl+6`):

| Kısayol | Hedef | Sekme |
| --- | --- | --- |
| `Ctrl+1` | Logs | Query Log |
| `Ctrl+2` | DNS | DNS Servers |
| `Ctrl+3` | DNS | Pools |
| `Ctrl+4` | DNS | Rules |
| `Ctrl+5` | Settings | (geçerli Settings sekmesi) |
| `Ctrl+6` | Logs | System Log |

- **[Personal DNS Servers](../dnsserver/SERVER.md):** SSH üzerinden bir Linux DNS çözümleyicisi kurun ve yönetin.
- **DNS Checker:** 9NS motoru çalışırken bir URL veya ana makine adı girin. Yanıtları CSV olarak dışa aktarın. PTR sorguları A ve AAAA yanıtlarındaki adresleri kullanır.
- **Logs → Query Log:** Etki alanı araması (`Ctrl+F`), durum filtresi, sayısal gecikme sıralaması ve engelleme, bypass etme veya inceleme için sağ tıklama eylemleriyle sınırlı sorgu geçmişi. Günlük görünümü ve varsayılan durum filtresi **Settings → General → Query Log** bölümünden değiştirilebilir.
- **Logs → System Log:** En son 5.000 tanılama iletisini Ctrl+F ile arayın, düzeye göre filtreleyin ve eşleşen girdileri kopyalayın. Otomatik kaydırmayı duraklatmak için yukarı kaydırın veya sürdürmek için **Latest** öğesini seçin. **Clear Log** yalnızca bellek içindeki geçmişi temizler.
- **DNS → DNS Servers:** Üst akış çözümleyicileri, varsayılan hedef ve satır içi gecikme testleri. Üç durumlu tümünü seç başlığıyla onay kutusu seçimi, toplu silme (her iki tabloda) ve toplu test (sunucularda) satır sonuçlarıyla ve sunucu başına EDNS ve DoH3 seçenekleri. **Public Resolvers** arama, ölçüm ve içe aktarma tarayıcısını açar.
- **DNS → Pools:** Yedek sunucuya geçiş, en hızlı sunucu, sıralı döngü veya rastgele stratejilerle DNS sunucu grupları. Havuz üyelerini ada veya protokole göre arayın ve tüm üyeleri bir kerede seçin veya temizleyin.
- **DNS → Rules:** İlk eşleşen yönlendirme ve engelleme kuralları, klavye ile yeniden sıralama ile.
- **Settings:** Dört sekme — *General* (dil, arka plan çalışması, günlük kaydı, Query Log görünümü), *DNS* (*Listener & Cache*, *System Integration*, *DNS Protection* ve *Validation & Diagnostics* olarak gruplanır), *Proxies* (gelen yerel iletme ve giden DNS vekil sunucusu) ve *Windows Service*.

Durum çubuğu canlı sorgu toplamlarını, engellenen sorguları, saniyedeki sorguları ve önbellek isabet oranını gösterir.

DNS Sorgu Denetçisi, olay özetini, isteği ve yanıtı ayırır. CNAME hedefleri, MX tercihi ve değişimi ile SRV önceliği, ağırlığı, portu ve hedefi dahil çözülmüş alanları ham onaltılık verilerin yanında gösterir. Eksik ve bozuk paket bölümleri açıkça işaretlenir. Kullanıcılar çözülmüş alanlarda arama yapabilir ve paket onaltılık, ASCII ve kaydırma satırlarını filtreleyebilir; onaltılık filtreleme gecikmeli uygulanır ve her görünür satırdaki ilk eşleşmeyi vurgular.

## Genel çözümleyici ve aktarıcı tarayıcısı

Tarayıcı, genel çözümleyiciler, aktarıcılar, ODoH sunucuları ve ODoH aktarıcıları dahil resmî [DNSCrypt çözümleyiciler deposu](https://github.com/DNSCrypt/dnscrypt-resolvers) ile eşitlenir. Ad, ülke ve protokole göre aramayı; DNSSEC, günlük yok ve filtre yok yetenek filtrelerini; canlı RTT ölçümünü destekler. Seçmek için bir satıra veya onay kutusuna tıklayın veya birden çok satırı seçmek için Ctrl/Shift tıklaması kullanın. Gecikme varsayılan olarak sayısal sıralanır ve eşik tabanlı renklerle gösterilir.

Kullanıcılar çözümleyici veya aktarıcı listelerini Markdown (`.md` veya `.markdown`), CSV ve TXT dosyalarından (8 MiB'a kadar) içe aktarabilir. İçe aktarmalar şu anda görüntülenen kataloğu değiştirir; **Refresh from Web** yerleşik depo listesini geri yükler. Bozuk damgalı öğeler tarayıcıda **Invalid** olarak işaretlenir ve geçersiz bir damganın çözümleyici yapılandırmasına içe aktarılması reddedilir. Aktarıcı damgaları bağımsız çözümleyici üst akışları olarak kabul edilmez. Tarayıcı ayrıca tek tıklamayla sunucu içe aktarma ve sunucu havuzu oluşturmayı destekler.

İçe aktarıcı, başında nokta olsun veya olmasın büyük/küçük harfe duyarsız uzantıları kabul eder ve baştaki bir UTF-8 bayt sırası işaretini kaldırır. Markdown girdileri `##` başlıkları ve kendi satırında bir damga kullanır. CSV, başlık adlarının normalleştirilmiş biçimlerini tanır (büyük/küçük harf, boşluklar, alt çizgiler ve kısa çizgiler yok sayılır); `stamp` ve `sdns` veya `resolverstamp` gibi takma adlar dahildir; bir alan `sdns://` ile başladığında başlıksız satırlar da kabul edilir. Tırnaklanmış CSV alanları virgül, çift tırnak ve satır sonları içerebilir. İsteğe bağlı yetenek alanları ve açıklamalar DNSSEC, günlük yok ve filtrelememe bayrakları sağlayabilir. TXT dosyaları boş satırları ve `#` veya `//` ile başlayan satırları yok sayar; bir damga tek başına veya bir girdi adından sonra görünebilir. Markdown `##` başlıkları içeren bir TXT dosyası Markdown olarak ayrıştırılır.

Okuma ve ayrıştırma hataları, arayüzün İngilizce tanılama metniyle eşleşmesini gerektirmek yerine kararlı `ListErrorCode` değerlerini kullanır. Kodlar 8 MiB boyut sınırını, boş girdiyi, okuma hatasını, ilerleme kaydetmeyen bir okumayı, sonlandırılmamış tırnaklanmış bir CSV alanını, girdi olmamasını ve desteklenmeyen bir uzantıyı birbirinden ayırır. Arayüz bu bilinen koşulları yerelleştirir ve işletim sisteminden gelen okuma ayrıntılarını ek metin olarak korur. `QFile::open()` dosya açma hataları Qt'nin `errorString()` ifadesini hâlâ doğrudan gösterir; henüz bu enum üzerinden sınıflandırılmazlar.

## Windows arka plan hizmeti

9NS, hiçbir kullanıcı oturum açmadığında Windows arka plan hizmeti olarak çalışabilir. Hizmet komutları şunları içerir:

```cmd
9ns.exe --install-service
9ns.exe --uninstall-service
9ns.exe --start-service
9ns.exe --stop-service
9ns.exe --enable-service-autostart
9ns.exe --disable-service-autostart
9ns.exe --service
```

Otomatik başlatmayı devre dışı bırakmak hizmeti Manuel olarak değiştirir; zaten çalışan bir hizmeti durdurmaz veya sonraki açık bir başlatmayı engellemez. Başlatma ve durdurma komutları, Hizmet Denetim Yöneticisi istenen durumu onaylayana kadar bekler. Kurulum bileşen seçimleri ve hizmet yükseltme davranışı için [install.md](../install/install.tr.md) belgesine bakın.

## Linux çözümleyici arka plan programı ve systemd birimleri

Linux'ta paketlenmiş yük, başlıksız bir çözümleyici (`9nsd`) ve iki systemd birimi içerir. Paket kurulumu hiçbir şeyi etkinleştirmez veya başlatmaz.

- **`9ns.service`**, `9nsd`'yi `CAP_NET_BIND_SERVICE` izni olan dinamik ayrıcalıksız bir kullanıcı olarak çalıştırır ve `/etc/9ns/config.json` dosyasını systemd kimlik bilgisi üzerinden okur. Bir profili `9nsd --check /etc/9ns/config.json` ile doğrulayın.
- **`9ns-dns.service`** isteğe bağlıdır ve `/etc/9ns/dns-override.conf` yazarak ana bilgisayar DNS'ini çözümleyiciye yönlendirir. Kendi oluşturmadığı hiçbir dosyaya dokunmayı reddeder; önceki çözümleyici davranışını geri yüklemek için durdurun.

Masaüstü uygulaması kendi önizleme yapılandırmasını `~/.config/9ns/config.json` yoluna yazar ve 1053 numaralı portta dinler; böylece hizmetle çakışmaz. Yalnızca hizmet profilindeki `system_dns: true` sistem yönlendirmesini ister.

## İsteğe bağlı çekirdek DNS koruma sürücüsü

NineNsFlt Windows Filtering Platform geri arama sürücüsü, çekirdek düzeyinde DNS çözümünü 9NS üzerinden zorlamak için loopback olmayan adreslere DNS trafiğini (UDP/TCP port 53) engeller. Taşınabilir pakete ve yerel yükleyiciye dahildir, ancak isteğe bağlıdır. Base Filtering Engine'e (BFE) bağlı bir çekirdek hizmeti olarak kurulur.

Sürücü varsayılan olarak test imzalıdır. Yalnızca test imzalama modu etkin bir test makinesinde kullanın ve paketi imzalamak için kullanılan sertifikaya güvenin veya güvenilir bir kod imzalama sertifikası kullanın. Koruyucu aktifken, 9NS'nin kendi düz DNS üst akış trafiğini de engeller; bunun yerine DoH, DoT, DoQ, ODoH veya DNSCrypt gibi şifreli bir üst akış kullanın.

## Yerel iletme vekil sunucusu

İsteğe bağlı yerel iletme vekil sunucusu, tek bir otomatik algılama TCP portunda **SOCKS5**, **SOCKS4/4a** ve **HTTP CONNECT** kabul eder. Yalnızca loopback üzerinde dinler (`127.0.0.1` ve kullanılabilir olduğunda `::1`), varsayılan olarak devre dışıdır ve GUI ile hizmet modlarında çalışır. Varsayılan port `1080`'dir; ayarlar bir sonraki motor başlatmasında etkili olur. Dolu bir vekil sunucu portu DNS'i durdurmadan günlüğe kaydedilir.

Ana bilgisayar adlarını istemcinin kendisinin çözümlemesi yerine 9NS üzerinden göndermek için SOCKS5 uzak ana bilgisayar adı çözümlemesini (genellikle `socks5h` olarak adlandırılır) veya SOCKS4a'yı kullanın. Bu aramalar normal DNS kurallarını, önbelleği, havuzları ve DNSSEC hattını izler ve Sorgu Günlüğü'nde görünür. Block kuralları bağlantıları reddeder; Local kuralları yapılandırılmış statik adresi kullanır. Bir Bypass kuralı, iletme hedefleri için DNS çözümlemesini baypas etmez ve sayısal adresler istemcinin zaten çözümlediği bir ana bilgisayar adını kurtaramaz.

İsteğe bağlı kullanıcı adı/parola kimlik doğrulaması SOCKS5 ve HTTP Basic'i destekler; her iki kimlik bilgisi de birlikte yapılandırılmalıdır. Kimlik doğrulama etkinken SOCKS4/4a reddedilir. Kimlik bilgileri korumalı yapılandırma dosyasında saklanır ancak ayrıca şifrelenmez. Vekil sunucu TCP CONNECT tünellerini ve **Düz HTTP isteklerini de ilet** seçeneği etkinken (varsayılan, `allow_plain_http`) mutlak biçimli düz HTTP iletmeyi destekler. SOCKS BIND veya UDP ASSOCIATE desteklemez. Bağlantılar 128 ile sınırlandırılmıştır ve 120 saniyelik bir aktarma boşta zaman aşımı vardır.

## Giden DNS üst akış vekil sunucusu

Ayrı `upstream_proxy` yapılandırma bloğu, desteklenen **DNS üst akış aktarımlarını** HTTP CONNECT veya SOCKS5 vekil sunucusu üzerinden yönlendirir. Yerel iletme vekil sunucusunun kabul ettiği uygulama bağlantılarını giden vekil sunucu üzerinden yönlendirmez.

`0` portu SOCKS5 için `1080` veya HTTP için `8080` seçer. DoH ve ODoH WinHTTP kullanır ve SOCKS5 değil HTTP vekil sunucusu gerektirir; vekil sunucu hedefe ulaştığı için önyükleme IP sabitleme atlanır. Düz DNS, vekil sunucu kullanılırken TCP kullanır ve DoT bir tünel kullanır. Desteklenmeyen birleşimler, doğrudan DNS'e sessizce geri dönmek yerine reddedilir ve bir DNS sorgu hatası doğrudan bağlantı yedeğini tetiklemez. Vekil sunucu ana bilgisayar adının kendisi tünelin dışında sistem tarafından çözülebilir. DoQ ve DNSCrypt üst akışları üst akış vekil sunucusuyla desteklenmez.

## Yapılandırma

Windows'ta yapılandırma `%ProgramData%\9NS\config.json` içinde saklanır. Linux'ta hizmet profili `/etc/9ns/config.json` ve masaüstü önizlemesi `~/.config/9ns/config.json` yolundadır. İsteğe bağlı `forward_proxy` ve `upstream_proxy` blokları varsayılan olarak devre dışıdır; bunları atlamak yalnızca DNS davranışını korur. Tam bir örnek için [`src/config/config.example.json`](../../src/config/config.example.json) belgesine bakın.
