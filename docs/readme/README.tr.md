<div align="center">

<img src="../../src/resources/9ns-mark.svg" alt="9NS" width="128" height="128">

# 9NS

**Windows ve Linux için gelişmiş sistem DNS istemcisi**

[English](../../README.md) · [العربية](README.ar.md) · [Deutsch](README.de.md) · [Español](README.es.md) · [فارسی](README.fa.md) · [Français](README.fr.md) · [हिन्दी](README.hi.md) · [Հայերեն](README.hy.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [Bahasa Melayu](README.ms.md) · [Русский](README.ru.md) · **Türkçe** · [简体中文](README.zh_CN.md)

</div>

<div align="center">
  <img src="../Main.png" alt="Logs, DNS ve Settings kenar çubuğu ile DNS Servers tablosunu gösteren 9NS ana penceresi" width="900">
</div>

## Genel bakış

**9NS**, Windows 10 ve 11 (x64) ile Linux (x86_64) için bir DNS istemcisi, vekil sunucusu ve yönlendirme motorudur. Yerel 53 numaralı bağlantı noktasından sistemin DNS isteklerini alır ve yapılandırılabilir üst akışlar, şifreli aktarımlar, sunucu havuzları ve filtreleme kuralları üzerinden yönlendirir.

Kurulum, yükseltme, katılımsız kurulum, onarım ve kaldırma için **[Kurulum ve Kaldırma Kılavuzu](../install/install.tr.md)** belgesine bakın.

## Özellikler

- **Şifreli DNS:** DNS over HTTPS (DoH), DoH over HTTP/3 (DoH3 türü kaydedilir ancak henüz uygulanmaz), DNS over TLS (DoT), DNS over QUIC (DoQ), DNSCrypt ve Oblivious DoH (ODoH); düz DNS de kullanılabilir.
- **Çözümleyici seçimi:** Yedek sunucuya geçiş, en hızlı sunucu, sırayla seçim veya rastgele seçim ile üst akış sunucularını ve havuzlarını yapılandırın. Üst akış başına EDNS seçenekleri yük boyutunu, istemci alt ağ öneklerini, NSID'yi, çerezleri ve özel seçenekleri kapsar.
- **Kurallar ve filtreleme:** Alan adlarını desene ve sorgu türüne göre yönlendirin veya engelleyin; hosts biçimli dosyaları ve engelleme listelerini içe aktarın.
- **DNSSEC:** Güvenli üst akış yanıtlarını doğrulayın ve güvenli, güvensiz, geçersiz veya belirsiz sonuçları bildirin.
- **Gizlilik denetimleri:** Çift yığınlı geri döngü, çok konumlu sızıntı azaltma ve beklenmedik bir kapanmadan sonra bağdaştırıcı DNS'ini geri yükleyebilen bir bekçi. İsteğe bağlı DNS ilkesi denetimleri enjekte edilmiş DNS'i yakalar, sistem TCP DNS'ini engeller ve tutsak portal oturum açma sırasında yerel DNS'i atlar.
- **Sorgu araçları:** Canlı sorgu geçmişine göz atın, çözülmüş ve ham paket ayrıntılarını inceleyin, sonuçları arayıp filtreleyin ve gecikmeyi gözden geçirin.
- **Çözümleyici tarayıcısı:** Genel çözümleyicileri ve aktarıcıları arayın, gecikmeyi ölçün, girdileri sıralayıp filtreleyin ve Markdown, CSV veya TXT listelerini içe aktarın. İçe aktarılan listeler, web'den yenilenene kadar görüntülenen kataloğun yerini alır.
- **İsteğe bağlı entegrasyonlar:** Bir Windows arka plan hizmeti veya Linux systemd çözümleyicisi çalıştırın, çekirdek DNS koruma sürücüsünü etkinleştirin veya yalnızca geri döngüde dinleyen bir SOCKS/HTTP CONNECT iletme vekil sunucusu sağlayın.
- **[Personal DNS Servers](../dnsserver/SERVER.md):** SSH üzerinden bir Linux DNS çözümleyicisi kurun ve yönetin.
- **DNS Checker:** 9NS motoru çalışırken bir URL veya ana makine adı girin.

Protokol ayrıntıları, arayüz araçları, çözümleyici içe aktarmaları ve vekil sunucusu sınırlamaları dahil tam özellik başvurusu için [features.md](../features/features.tr.md) belgesine bakın.

## Gereksinimler

### Windows

- Windows 10 veya 11, 64 bit x64.
- Uygulamayı çalıştırmak için yönetici yetkileri; yerel DNS ve bağdaştırıcı ayarlarını yönetir.
- İsteğe bağlı çekirdek sürücüsü Windows Driver Kit ve güvenilir bir imzalama sertifikası veya test imzası yapılandırması gerektirir.

### Linux

- systemd'li bir x86_64 dağıtımı (Debian, Ubuntu, Fedora ve RHEL nitelikli hedeflerdir).
- Qt 6.12.1, QUIC ve HPKE destekli OpenSSL 3, libsodium, libcurl ve libsystemd.
- Paketlenmiş `9ns.service` hizmetini 53 numaralı portta çalıştırmak için yönetici yetkileri. Masaüstü uygulaması normal kullanıcı olarak çalışır ve 1053 numaralı portta önizleme yapar.

## Derleme

MSYS2 UCRT64 kabuğunda CMake, Ninja, Qt 6.12.1, GCC 16.2.x, C++26, OpenSSL, libsodium, libssh ve nlohmann-json ile derleyin:

```bash
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR="$(cygpath -m "$MSYSTEM_PREFIX")"
cmake --build build-win
```

Linux üzerinde aynı sabitlenmiş araç zinciriyle CMake, Ninja ile yerel olarak derleyin:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

`-DNS9_FORMAT=DEB` veya `-DNS9_FORMAT=RPM` ve `cpack` ile `9ns_1.5.7_amd64.deb` veya `9ns-1.5.7.x86_64.rpm` oluşturun. Tam araç zinciri sabitlemesi ve paketleme kuralları için [CONTRIBUTING.md](../../CONTRIBUTING.md) belgesine bakın.

Linux üzerinde [`scripts/setup-mxe-cross.sh`](../../scripts/setup-mxe-cross.sh) artık yerel derleme için gerekli değildir; Linux'tan Windows ikilisini çapraz derlemek için kalır. Derleme, test ve paketleme ayrıntıları için [CONTRIBUTING.md](../../CONTRIBUTING.md) belgesine bakın.

## Yapılandırma

Windows'ta uygulama yapılandırması `%ProgramData%\9NS\config.json` dosyasında saklanır. Linux'ta hizmet profili `/etc/9ns/config.json` ve masaüstü önizlemesi `~/.config/9ns/config.json` yolundadır. İsteğe bağlı proxy ayarları ve eksiksiz bir örnek [`src/config/config.example.json`](../../src/config/config.example.json) dosyasında belgelenmiştir.

### İlk başlatma ve DNS ayarları

İlk çalıştırma sihirbazını tamamlayarak `config.json` içinde `"First start wizard": true` kaydedin. İptal dosyayı değiştirmez ve sihirbaz bir sonraki açılışta geri döner. Bu işareti olmayan bir yapılandırmanız zaten varsa 9NS değiştirmeden önce sorar. Kaydetme ve motoru başlatma ayrı seçimlerdir. Sihirbaz, yakalama (`*`) ile başlayan ve geçerli varsayılan sunucuyu veya havuzu kullanan düzenlenebilir bir **Varsayılan** kural ekler. Sonda kalır ve Kurallar arayüzünde silinemez; yeni kurallar onun üstüne eklenir.

**Ayarlar → DNS → Doğrulama ve Tanılama** bölümünde **Test ana bilgisayar adı** (`test_hostname`) varsayılanı `example.com`'dur. Test ettiğiniz sunucular bu adı alır; bu yüzden herkese açık bir ana bilgisayar adı seçin. **Eşzamanlı sunucu kontrolleri** (`concurrent_server_checks`) varsayılanı 10'dur (aralık 1–64). Genel Çözümleyiciler tarayıcısında bu sınırın üzerindeki kontroller boş bir yuva bekler. Yeni elle testlere başlamadan önce kaydedin; bu ayarlar otomatik En hızlı havuz kontrollerini yönetmez.

**DNS Koruması** grubu dört isteğe bağlı ayar içerir (hepsi varsayılan olarak `false`):

- `clear_dns_cache_on_change`, değişen bir yapılandırma kaydedildiğinde, içe aktarıldığında veya yeniden yüklendiğinde çalışan masaüstü çözümleyicisinin yanıt önbelleğini temizler ve Windows DNS istemcisi önbelleğini temizlemeye çalışır. Taslak düzenlemeleri, başarısız yazmalar ve hiçbir şeyi değiştirmeyen kayıtlar her iki önbelleği de temizlemez. Windows hizmetinin kendi önbelleği vardır ve kayıtlı ayarları yeniden başlatmada okur.
- `intercept_injected_dns`, üçüncü taraf filtrelerin uzak çözümleyicilere DNS enjekte edememesi için UDP 53 numaralı portu 9NS üzerinden zorlar. İsteğe bağlı NineNsFlt çekirdek DNS koruması tarafından uygulanır.
- `block_system_dns_tcp`, sistem çözümleyicisinden loopback olmayan hedeflere düz TCP üzerinden DNS'i engeller. Loopback izinlidir. NineNsFlt sürücüsü tarafından da uygulanır.
- `captive_portal_and_local_bypass`, tutsak portalları algılar ve yerel adları (ve portal oturum açma trafiğini) portal oturumu başına beş dakikaya kadar bağdaştırıcının DNS'ine yönlendirir.

**Ayarlar → Genel → Sorgu Günlüğü**, kullanıcı başına görünüm tercihlerini içerir (Sorgu Günlüğü'nü göster/gizle ve varsayılan durum filtresi). Bunlar `config.json` içinde değil, kullanıcı ayarlarında saklanır.

Çözümleyici tarayıcısı resmî [DNSCrypt genel çözümleyiciler ve aktarıcılar deposu](https://github.com/DNSCrypt/dnscrypt-resolvers) ile eşitlenir. Kullanıcı içe aktarmaları 8 MiB'a kadar Markdown (`.md`/`.markdown`), CSV ve TXT dosyalarını kabul eder; her kayıt geçerli bir `sdns://` damgası içermelidir.

## Kurulum ve kaldırma

Windows'ta yerel kurulum sihirbazı (`9NS-Setup-1.5.7.exe`) ve MSI paketi (`9NS-Setup-1.5.7.msi`) kurulum, yükseltme, onarım ve kaldırmayı destekler. Taşınabilir bir ZIP (`9ns-windows-x64.zip`) de yayımlanır.

Linux'ta dağıtım paketini `sudo apt install ./9ns_1.5.7_amd64.deb` veya `sudo dnf install ./9ns-1.5.7.x86_64.rpm` ile kurun. Paket masaüstü uygulamasını (`/usr/bin/9ns`), başlıksız çözümleyiciyi (`/usr/libexec/9ns/9nsd`) ve iki systemd birimini içerir. Kurulum sırasında hiçbir şey etkinleştirilmez veya başlatılmaz: `/usr/share/9ns/config.json` örneğinden `/etc/9ns/config.json` oluşturun, ardından `sudo systemctl enable --now 9ns.service` çalıştırın. Ayrı `9ns-dns.service` isteğe bağlıdır ve ana bilgisayar DNS'ini çözümleyiciye yönlendirir.

Ön koşullar, komut satırı seçenekleri, veri saklama davranışı ve kurtarma notları için [install.md](../install/install.tr.md) belgesine bakın.

## Bağış

9NS ücretsiz ve açık kaynaklıdır. Bitcoin bağışıyla projenin bakımını destekleyebilirsiniz.

**BTC (Native SegWit / bech32):**

```
bc1qe0fg8qsc6n7ffke22qz38727e0nxnersq0en2u
```

Aynı adrese uygulamadaki **9NS Hakkında** bölümünden ve genel çözümleyici tarayıcısındaki **Bağış** düğmesinden ulaşabilirsiniz.

---
## Lisans

9NS, GNU Affero General Public License v3.0 kapsamında lisanslanmıştır. Ayrıntılar için [LICENSE](../../LICENSE) dosyasına bakın.
