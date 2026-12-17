# 9NS – Özellik Başvurusu

[English](features.md) · [العربية](features.ar.md) · [Deutsch](features.de.md) · [Español](features.es.md) · [فارسی](features.fa.md) · [Français](features.fr.md) · [हिन्दी](features.hi.md) · [Հայերեն](features.hy.md) · [日本語](features.ja.md) · [한국어](features.ko.md) · [Bahasa Melayu](features.ms.md) · [Русский](features.ru.md) · **Türkçe** · [简体中文](features.zh_CN.md)

9NS, bir Windows sistem DNS istemcisi, vekil sunucusu ve yönlendirme motorudur. Yerel 53 numaralı portta sistem DNS trafiğini dinler ve istekleri yapılandırılmış üst akışlar, havuzlar, kurallar ve isteğe bağlı güvenlik entegrasyonları üzerinden yönlendirir. Bu sayfa uygulamanın temel yeteneklerini açıklar; proje genel bakışı için [README.md](../../README.md), kurulum, onarım ve kaldırma talimatları için [install.md](../install/install.md) belgesine bakın.

## DNS protokolleri ve çözümleyici damgaları

9NS şu üst akış protokollerini destekler:

- **Düz DNS:** 53 numaralı portta geleneksel UDP ve TCP, yedekleme ve zaman aşımı denetimleriyle.
- **DNS over HTTPS (DoH):** HTTP/2 üzerinden şifreli DNS. Yapılandırılabilir önyükleme IP'leri, bir çözümleyiciye ana bilgisayar adı ile ulaşırken DNS önyükleme bağımlılığından kaçınabilir.
- **DNS over TLS (DoT):** TCP 853 numaralı portta TLS, Server Name Indication (SNI) ve Windows Kök Sertifika Deposu doğrulaması ile.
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

Servers & Pools arayüzü satır içi üst akış testlerini ve havuz yönetimini destekler.

Elle yapılan testler `test_hostname` için A sorgusu gönderir (varsayılan `example.com`). Sonda nokta içermeyen, herkese açık bir ana bilgisayar adı kullanın. Genel çözümleyici tarayıcısında `concurrent_server_checks` eşzamanlı test sayısını sınırlar (varsayılan 10, aralık 1–64); diğer testler sırada bekler. Testten önce DNS ayarlarını kaydedin. Bu ayarlar en hızlı sunucuyu seçen havuzun otomatik kontrollerini değiştirmez.

## Kurallar, hosts dosyaları ve filtreleme

Kural motoru kuralları sırayla değerlendirir ve ilk eşleşen kuralı kullanır. Desenler `*.example.com`, `*` ve `ad*.domain.org` gibi joker karakterleri destekler; kural düzenleyicisinde ana bilgisayar adlarını noktalı virgül veya yeni satırlarla ayırın.

İlk çalıştırma sihirbazı düzenlenebilir bir varsayılan kural ekler. Kural başlangıçta `*` ile eşleşir ve varsayılan sunucuyu veya havuzu kullanır. Arayüzde bu kural taşınamaz veya silinemez; yeni kurallar onun üstüne eklenir.

Kurallar DNS sorgu türüne (A, AAAA, PTR veya ANY gibi) göre kısıtlanabilir. Geri döngü proxy’si ağ arabirimine bağlı kuralları desteklemez. Eylemler şunları içerir:

- **Process:** Sorguyu seçili bir üst akışa veya havuza yönlendirin.
- **Block:** NXDOMAIN, boş bir IP (`0.0.0.0` veya `::`), REFUSED döndürün veya isteği sessizce düşürün.
- **Bypass:** Yapılandırılmış vekil yolu yerine sistem ağ bağdaştırıcısı üzerinden doğrudan çözümleyin.
- **Local:** Yapılandırılmış bir statik IPv4 veya IPv6 adresi döndürün.

Hosts biçimli dosyalar ve engelleme listeleri kural iş akışına içe aktarılabilir.

## DNSSEC doğrulaması

Desteklenen güvenli üst akış yanıtları için 9NS, Authenticated Data (AD) bitini doğrular ve RRSIG geçerliliğini başlangıç ve bitiş zamanlarına göre denetler. Sonuçlar **Secure**, **Insecure**, **Bogus** veya **Indeterminate** olarak bildirilir. Bogus yanıtlar, doğrulamada başarısız olan yanıtları kabul etmekten kaçınmak için SERVFAIL olarak döndürülür.

## Gizlilik, bağdaştırıcı DNS'i ve kurtarma

9NS, aktif ağ bağdaştırıcılarında çift yığınlı loopback DNS adresleri (`127.0.0.1` ve `::1`) yapılandırır ve `DisableSmartNameResolution` ilkesini yöneterek Windows çok konumlu DNS sızıntılarını azaltır.

İzole bir çökme kurtarma bekçisi ana vekil sunucuyu izler ve beklenmeyen bir sonlandırmadan sonra özgün bağdaştırıcı DNS ayarlarını geri yükleyebilir. Uygulama ayrıca açık bir DNS geri yükleme komutu sunar: `9ns.exe --restore-dns`.

## Arayüz ve tanılama

Uygulama, kenar çubuğu üzerinden şu temel görünümleri sunar (`Ctrl+1`–`Ctrl+5`):

- **Sorgu Günlüğü (Query Log):** Etki alanı araması (`Ctrl+F`), durum filtresi, sayısal gecikme sıralaması ve engelleme, baypas etme veya inceleme için sağ tıklama eylemleriyle sınırlı sorgu geçmişi. Günlük görünümü ve varsayılan durum filtresi **Ayarlar → Genel → Sorgu Günlüğü** bölümünden değiştirilebilir.
- **Servers & Pools:** Üst akış sunucuları, havuzlar, varsayılan hedef ve satır içi gecikme testleri. Havuz üyelerini ada veya protokole göre arayın ve tüm üyeleri bir kerede seçin veya temizleyin. Üç durumlu tümünü seç başlığıyla onay kutusu seçimi, satır başına sonuçla toplu silme ve test, sunucu başına EDNS/HTTP/3 seçenekleri.
- **Kurallar (Rules):** İlk eşleşen yönlendirme ve engelleme kuralları, klavye ile yeniden sıralama ile.
- **Ayarlar (Settings):** Dinleyici ve önbellek seçenekleri, güvenlik, arka plan çalışması, günlük kaydı ve isteğe bağlı yerel iletme vekil sunucusu ayarları.
- **Günlük (Log):** En son 5.000 tanılama iletisini Ctrl+F ile arayın, düzeye göre filtreleyin ve eşleşen girdileri kopyalayın. Otomatik kaydırmayı duraklatmak için yukarı kaydırın veya sürdürmek için **En son** öğesini seçin. **Günlüğü Temizle** yalnızca bellek içindeki geçmişi temizler.

Durum çubuğu canlı sorgu toplamlarını, engellenen sorguları, saniyedeki sorguları ve önbellek isabet oranını gösterir.

DNS Sorgu Denetçisi, olay özetini, isteği ve yanıtı ayırır. CNAME hedefleri, MX tercihi ve değişimi ile SRV önceliği, ağırlığı, portu ve hedefi dahil çözülmüş alanları ham onaltılık verilerin yanında gösterir. Eksik ve bozuk paket bölümleri açıkça işaretlenir. Kullanıcılar çözülmüş alanlarda arama yapabilir ve paket onaltılık, ASCII ve kaydırma satırlarını filtreleyebilir; onaltılık filtreleme gecikmeli uygulanır ve her görünür satırdaki ilk eşleşmeyi vurgular.

## Genel çözümleyici ve aktarıcı tarayıcısı

Tarayıcı, genel çözümleyiciler, aktarıcılar, ODoH sunucuları ve ODoH aktarıcıları dahil resmi [DNSCrypt çözümleyiciler deposu](https://github.com/DNSCrypt/dnscrypt-resolvers) ile senkronize olur. Ad, ülke ve protokole göre aramayı; DNSSEC, günlük yok ve filtre yok yetenek filtrelerini; canlı RTT ölçümünü destekler. Seçmek için bir satıra veya onay kutusuna tıklayın veya birden çok satırı seçmek için Ctrl/Shift tıklaması kullanın. Gecikme varsayılan olarak sayısal sıralanır ve eşik tabanlı renklerle gösterilir.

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

Otomatik başlatmayı devre dışı bırakmak hizmeti Manuel olarak değiştirir; zaten çalışan bir hizmeti durdurmaz veya sonraki açık bir başlatmayı engellemez. Başlatma ve durdurma komutları, Hizmet Denetim Yöneticisi istenen durumu onaylayana kadar bekler. Kurulum bileşen seçimleri ve hizmet yükseltme davranışı için [install.md](../install/install.md) belgesine bakın.

## İsteğe bağlı çekirdek DNS koruma sürücüsü

NineNsFlt Windows Filtering Platform geri arama sürücüsü, çekirdek düzeyinde DNS çözümünü 9NS üzerinden zorlamak için loopback olmayan adreslere DNS trafiğini (UDP/TCP port 53) engeller. Taşınabilir pakete ve yerel yükleyiciye dahildir, ancak isteğe bağlıdır. Base Filtering Engine'e (BFE) bağlı bir çekirdek hizmeti olarak kurulur.

Sürücü varsayılan olarak test imzalıdır. Yalnızca test imzalama modu etkin bir test makinesinde kullanın ve paketi imzalamak için kullanılan sertifikaya güvenin veya güvenilir bir kod imzalama sertifikası kullanın. Koruyucu aktifken, 9NS'nin kendi düz DNS üst akış trafiğini de engeller; bunun yerine DoH, DoT, DoQ, ODoH veya DNSCrypt gibi şifreli bir üst akış kullanın.

## Yerel iletme vekil sunucusu

İsteğe bağlı yerel iletme vekil sunucusu, tek bir otomatik algılama TCP portunda **SOCKS5**, **SOCKS4/4a** ve **HTTP CONNECT** kabul eder. Yalnızca loopback üzerinde dinler (`127.0.0.1` ve kullanılabilir olduğunda `::1`), varsayılan olarak devre dışıdır ve GUI ile hizmet modlarında çalışır. Varsayılan port `1080`'dir; ayarlar bir sonraki motor başlatmasında etkili olur. Dolu bir vekil sunucu portu DNS'i durdurmadan günlüğe kaydedilir.

Ana bilgisayar adlarını istemcinin kendisinin çözümlemesi yerine 9NS üzerinden göndermek için SOCKS5 uzak ana bilgisayar adı çözümlemesini (genellikle `socks5h` olarak adlandırılır) veya SOCKS4a'yı kullanın. Bu aramalar normal DNS kurallarını, önbelleği, havuzları ve DNSSEC hattını izler ve Sorgu Günlüğü'nde görünür. Block kuralları bağlantıları reddeder; Local kuralları yapılandırılmış statik adresi kullanır. Bir Bypass kuralı, iletme hedefleri için DNS çözümlemesini baypas etmez ve sayısal adresler istemcinin zaten çözümlediği bir ana bilgisayar adını kurtaramaz.

İsteğe bağlı kullanıcı adı/parola kimlik doğrulaması SOCKS5 ve HTTP Basic'i destekler; her iki kimlik bilgisi de birlikte yapılandırılmalıdır. Kimlik doğrulama etkinken SOCKS4/4a reddedilir. Kimlik bilgileri korumalı yapılandırma dosyasında saklanır ancak ayrıca şifrelenmez. Vekil sunucu yalnızca TCP CONNECT'i destekler—SOCKS BIND, UDP ASSOCIATE veya sıradan HTTP iletmeyi değil. Bağlantılar 128 ile sınırlandırılmıştır ve 120 saniyelik bir aktarma boşta zaman aşımı vardır.

## Giden DNS üst akış vekil sunucusu

Ayrı `upstream_proxy` yapılandırma bloğu, desteklenen **DNS üst akış aktarımlarını** HTTP CONNECT veya SOCKS5 vekil sunucusu üzerinden yönlendirir. Yerel iletme vekil sunucusunun kabul ettiği uygulama bağlantılarını giden vekil sunucu üzerinden yönlendirmez.

`0` portu SOCKS5 için `1080` veya HTTP için `8080` seçer. DoH ve ODoH WinHTTP kullanır ve SOCKS5 değil HTTP vekil sunucusu gerektirir; vekil sunucu hedefe ulaştığı için önyükleme IP sabitleme atlanır. Düz DNS, vekil sunucu kullanılırken TCP kullanır ve DoT bir tünel kullanır. Desteklenmeyen birleşimler, doğrudan DNS'e sessizce geri dönmek yerine reddedilir ve bir DNS sorgu hatası doğrudan bağlantı yedeğini tetiklemez. Vekil sunucu ana bilgisayar adının kendisi tünelin dışında sistem tarafından çözülebilir. DoQ ve DNSCrypt üst akışları üst akış vekil sunucusuyla desteklenmez.

## Yapılandırma

Yapılandırma `%ProgramData%\9NS\config.json` içinde saklanır. İsteğe bağlı `forward_proxy` ve `upstream_proxy` blokları varsayılan olarak devre dışıdır; bunları atlamak yalnızca DNS davranışını korur. Tam bir örnek için [`src/config/config.example.json`](../../src/config/config.example.json) belgesine bakın.
