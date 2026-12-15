<div align="center">

<img src="../../src/resources/9ns-mark.svg" alt="9NS" width="128" height="128">

# 9NS

**Windows için gelişmiş sistem DNS istemcisi**

[English](../../README.md) · [العربية](README.ar.md) · [Deutsch](README.de.md) · [Español](README.es.md) · [فارسی](README.fa.md) · [Français](README.fr.md) · [हिन्दी](README.hi.md) · [Հայերեն](README.hy.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [Bahasa Melayu](README.ms.md) · [Русский](README.ru.md) · **Türkçe** · [简体中文](README.zh_CN.md)

</div>

## Genel bakış

**9NS**, Windows 10 ve 11 (x64) için bir DNS istemcisi, proxy ve yönlendirme motorudur. Yerel 53 numaralı bağlantı noktasından sistemin DNS sorgularını alır ve filtreleme kurallarıyla şifreleme ayarlarına göre seçilen sunuculara veya havuzlara iletir.

Kurulum, yükseltme, katılımsız kurulum, onarım ve kaldırma için [install.md](../install/install.tr.md) kılavuzuna bakın.

## Özellikler

- DoH, DoT, DoQ, DNSCrypt ve ODoH ile şifreli DNS ya da düz DNS kullanın.
- Sunucular ve havuzlar için yedek sunucuya geçiş, en hızlı sunucu, sırayla seçim veya rastgele seçim yöntemlerinden birini belirleyin.
- Alan adı kalıbına ve sorgu türüne göre yönlendirin veya engelleyin. Hosts dosyalarını ve engelleme listelerini içe aktarın.
- DNSSEC ile yanıtları doğrulayın ve güvenli, güvensiz, geçersiz veya belirsiz sonuçları görüntüleyin.
- IPv4 ve IPv6 geri döngü arabirimlerini kullanın, birden çok ağ bağlantısında DNS sızıntılarını azaltın. İzleme işlemi, beklenmedik kapanmalardan sonra ağ bağdaştırıcılarının DNS ayarlarını geri yükleyebilir.
- Canlı sorgu geçmişinde arama ve filtreleme yapın, ham ve çözümlenmiş paketleri inceleyin ve gecikmeyi ölçün.
- Genel çözümleyicileri ve aktarıcıları arayın, sıralayın, filtreleyin ve yanıt sürelerini karşılaştırın. İçe aktarılan liste, web üzerinden yenilenene kadar görüntülenen kataloğun yerini alır.
- İsteğe bağlı olarak arka planda bir Windows hizmeti çalıştırın, çekirdek düzeyinde DNS koruma sürücüsünü etkinleştirin veya yalnızca geri döngü arabiriminde dinleyen bir SOCKS/HTTP CONNECT proxy sunucusu kullanın.

Protokoller, arayüz araçları, içe aktarma ve proxy sınırlamaları için [features.md](../features/features.md) belgesine bakın.

## Gereksinimler

- Windows 10 veya 11 (x64).
- Yerel DNS ve ağ bağdaştırıcısı ayarlarını yönetmek için yönetici yetkileri.
- İsteğe bağlı çekirdek sürücüsü için Windows Driver Kit ve güvenilir bir imzalama sertifikası veya test imzası yapılandırması gerekir.

## Derleme

Gerekli bileşenleri yükleyin (CMake, Ninja, Qt 6.12.1, GCC 16.2.x, C++26, OpenSSL, libsodium, nlohmann-json). MSYS2 UCRT64 kabuğunda proje kök dizininden şu komutları çalıştırın.

```bash
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR="$(cygpath -m "$MSYSTEM_PREFIX")"
cmake --build build-win
```

Linux üzerinde [scripts/setup-mxe-cross.sh](../../scripts/setup-mxe-cross.sh) betiği MXE ile Qt bağımlılıklarını derler, uygulamayı ve testleri Windows için çapraz derler ve Wine altında CTest çalıştırır. Derleme, test ve paketleme için [CONTRIBUTING.md](../../CONTRIBUTING.md) belgesine bakın.

## Yapılandırma

Ayarlar `%ProgramData%\9NS\config.json` dosyasına kaydedilir. İsteğe bağlı proxy ayarlarını da içeren eksiksiz örnek [src/config/config.example.json](../../src/config/config.example.json) dosyasındadır.

İlk çalıştırma sihirbazı yapılandırmayı kaydeder, ardından DNS motorunun başlatılıp başlatılmayacağını sorar. Listenin sonunda kalan, düzenlenebilir bir varsayılan kural ekler. DNS ayarlarından elle yapılan testlerde kullanılacak ana bilgisayar adını ve aynı anda sınanacak sunucu sayısını belirleyebilirsiniz.

Tarayıcı, [DNSCrypt](https://github.com/DNSCrypt/dnscrypt-resolvers) projesinin resmî genel çözümleyici ve aktarıcı deposuyla eşitlenir. En fazla 8 MiB boyutundaki Markdown (`.md` veya `.markdown`), CSV ve TXT dosyalarını içe aktarabilirsiniz. Her kayıtta geçerli bir `sdns://` damgası bulunmalıdır.

## Kurulum ve kaldırma

Kurulum sihirbazı ve komut satırı aracı kurulum, yükseltme, onarım ve kaldırma işlemlerini destekler. Ön koşullar, komut satırı seçenekleri, veri saklama ve kurtarma için [install.md](../install/install.tr.md) belgesine bakın.

## Bağış

9NS ücretsiz ve açık kaynaklıdır. Bitcoin bağışıyla projenin bakımını destekleyebilirsiniz.

**BTC (Native SegWit / bech32)**

```
bc1qe0fg8qsc6n7ffke22qz38727e0nxnersq0en2u
```

Aynı adrese uygulamadaki **9NS Hakkında** bölümünden ve genel çözümleyici tarayıcısındaki **Bağış** düğmesinden ulaşabilirsiniz.

---

## Lisans

9NS, GNU Affero General Public License v3.0 kapsamında lisanslanmıştır. Ayrıntılar için [LICENSE](../../LICENSE) dosyasına bakın.
