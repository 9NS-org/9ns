# Kurulum, yükseltme, onarım ve kaldırma

[English](install.md) · [العربية](install.ar.md) · [Deutsch](install.de.md) · [Español](install.es.md) · [فارسی](install.fa.md) · [Français](install.fr.md) · [हिन्दी](install.hi.md) · [Հայերեն](install.hy.md) · [日本語](install.ja.md) · [한국어](install.ko.md) · [Bahasa Melayu](install.ms.md) · [Русский](install.ru.md) · **Türkçe** · [简体中文](install.zh_CN.md)

[9NS · README](../readme/README.tr.md)

Bu kılavuz tüm Windows kullanıcıları için yerel `9NS-Setup-1.5.4.exe` yükleyicisini, MSI paketi `9NS-Setup-1.5.4.msi` dosyasını, taşınabilir arşiv `9ns-windows-x64.zip` dosyasını ve yerel Linux paketleri `9ns_1.5.4_amd64.deb`, `9ns-1.5.4.x86_64.rpm` ile AppImage dosyasını kapsar. Windows sihirbazı ve komut satırı seçenekleri, isteğe bağlı Inno Setup betiğinden ayrıdır.

## Linux paketleri

Debian ve RPM paketleri aynı yükü kurar:

| Yol | Amaç |
| --- | --- |
| `/usr/bin/9ns` | Normal kullanıcı olarak çalıştırılan Qt masaüstü uygulaması. |
| `/usr/libexec/9ns/9nsd` | `9ns.service` tarafından kullanılan başlıksız çözümleyici. |
| `/usr/libexec/9ns/9ns-dns` | `9ns-dns.service` ile yönetilen isteğe bağlı ana bilgisayar DNS geçersiz kılma yardımcısı. |
| `/usr/lib/systemd/system/9ns.service` | Sistem çözümleyici birimi. |
| `/usr/lib/systemd/system/9ns-dns.service` | Ana bilgisayar DNS'ini çözümleyiciye yönlendiren isteğe bağlı birim. |
| `/usr/share/9ns/config.json` | Örnek hizmet profili. |
| `/usr/share/applications/9ns.desktop`, `/usr/share/icons/hicolor/scalable/apps/9ns.svg` | Masaüstü girdisi ve simge. |
| `/usr/share/doc/9ns/copyright` | AGPL-3.0 lisans metni. |

`sudo apt install ./9ns_1.5.4_amd64.deb` veya `sudo dnf install ./9ns-1.5.4.x86_64.rpm` ile kurun. Kurulum hiçbir birimi etkinleştirmez veya başlatmaz ve `/etc/resolv.conf` dosyasına dokunmaz.

### Sistem hizmetini yapılandırma ve başlatma

```bash
sudo install -d -m 0700 /etc/9ns
sudo install -o root -g root -m 0600 /usr/share/9ns/config.json /etc/9ns/config.json
sudo systemctl enable --now 9ns.service
systemctl status 9ns.service
```

Hizmet, `CAP_NET_BIND_SERVICE` izni olan dinamik ayrıcalıksız bir kullanıcı olarak çalışır, profili systemd kimlik bilgisi üzerinden okur ve hazır olduğunu systemd'ye bildirir. `/etc/9ns/config.json` olmadan başlamayı reddeder. Bir profili bir şey başlatmadan `/usr/libexec/9ns/9nsd --check /etc/9ns/config.json` ile doğrulayın.

Masaüstü uygulaması kendi önizleme yapılandırmasını `~/.config/9ns/config.json` yoluna yazar ve 1053 numaralı portta dinler; böylece hizmetle çakışmaz. Yalnızca hizmet profilindeki `system_dns: true` sistem yönlendirmesini ister.

### İsteğe bağlı ana bilgisayar DNS'i

`9ns-dns.service` varsayılan olarak devre dışıdır. Ana bilgisayar DNS'ini 9NS üzerinden yönlendirmek için:

```bash
sudo systemctl enable --now 9ns-dns.service
```

`/etc/9ns/dns-override.conf` yazar ve kendi oluşturmadığı hiçbir dosyaya dokunmayı reddeder. Önceki çözümleyici davranışını geri yüklemek için durdurun.

### Yükseltme ve kaldırma

```bash
sudo apt install ./9ns_1.5.4_amd64.deb   # veya: sudo dnf upgrade -y ./9ns-1.5.4.x86_64.rpm
sudo apt remove 9ns                        # veya: sudo dnf remove 9ns
```

Yükseltmeler, yardımı değiştirmeden önce hizmeti durdurur ve inceleme için durmuş bırakır. Kaldırma her iki birimi de durdurur, geçersiz kılma dosyasını kaldırır ve `/etc/9ns/` ile masaüstü uygulamasının `~/.config/9ns/` klasörüne dokunmaz.

### Diğer Linux artıkları

Eşleşen DEB/RPM olmayan dağıtımlar için bir AppImage (`9ns-1.5.4-x86_64.AppImage`) de yayımlanır. Çalıştırılabilir işaretleyip doğrudan çalıştırın; systemd ile kayıtlı değildir. Taşınabilir Windows arşivi `9ns-windows-x64.zip`, kurulum oluşturucusu ve elle dağıtım için kullanılan bir derleme artığıdır; normal kullanım için yerel yükleyiciyi tercih edin.

## Windows yükleyicisi

İki yerel paket yayımlanır: `9NS-Setup-1.5.4.exe` (aşağıda anlatılan sihirbaz ve komut satırı yükleyicisi) ve `9NS-Setup-1.5.4.msi` (kurumsal dağıtım için MSI sarmalayıcısı). MSI, `INSTALLSERVICE` ve `INSTALLDRIVER` özelliklerini açığa çıkarır ve EXE ile aynı bileşen varsayılanlarını izler. Etkileşimli kurulumlar için EXE'yi, dağıtım araçlarınız MSI gerektiriyorsa MSI'yi tercih edin.

## Gereksinimler

- Windows 10 veya 11 (x64).
- Yükleyici yönetici yetkisi ister.
- İsteğe bağlı DNS koruma sürücüsü Windows imza koşullarını karşılamalıdır. Test imzalarını yalnızca riskleri anlayıp kabul ediyorsanız etkinleştirin.

Windows ve x64 uyumu, sistemdeki `tar.exe`, hedef, izinler, boş alan ve çalışan 9NS süreçleri ile hizmetleri denetlenir.

## Kurulum

1. `9NS-Setup-1.5.4.exe` dosyasını çalıştırıp lisansı okuyun.
2. Varsayılanlar için **Typical**, klasör ve bileşen seçimi için **Custom** seçeneğini kullanın.
3. Seçimleri kontrol edip bekleyin. Uygulama yalnızca başlatma seçiliyken **Finish** düğmesine tıklarsanız açılır.

Yeni kurulumda masaüstü ve Başlat kısayolları seçilidir. Arka plan hizmeti ve çekirdek DNS koruması varsayılan olarak seçili değildir. Sürücü kurulumu uyumlu imzalı bir sürücü veya uygun şekilde yapılandırılmış bir test makinesi gerektirir.

Uygulamanın ilk çalıştırma sihirbazı yükleyiciden ayrıdır. Yapılandırmayı kaydetmek için uygulamada **Finish** seçin, ardından DNS motorunu başlatıp başlatmamaya karar verin. İptal yapılandırma dosyasını değiştirmez. Eski bir kurulumdan korunmuş ancak tamamlanma işareti olmayan geçerli bir yapılandırma varsa uygulama değiştirmeden önce sorar.

### Var olan kurulumu yükseltme

Yükseltmeden önce bildirim alanından 9NS'i kapatın ve hizmeti normal şekilde durdurun; böylece bağdaştırıcı DNS ayarlarını geri yükleyebilir. Çekirdek sürücüyü yeniden kuruyorsanız önce `NineNsFlt` hizmetini durdurun. Normal kurulum çalışan uygulama veya hizmet süreçlerini sonlandırmaz.

Kayıtlı kurulumlar yerinde yükseltilir. `%ProgramData%\9NS` içindeki ayarlar ve DNS yedekleri ile kurulum kökündeki `config.json` korunur. Seçimi kaldırılan entegrasyonlar silinmek yerine kurulu kalır. Hizmet yolu güncellenirken mevcut hizmet hesabı, başlatma ve kurtarma ayarları korunur. Yeni kaydedilen hizmet bir sonraki Windows açılışında başlar.

### Kurulum hataları ve kurtarma

Yükleyici, yük dosyalarını değiştirmeden önce planlanan dosya sahipliğini kaydeder. Kurulum başarısız olursa `9ns.exe` henüz kopyalanmamış olsa bile kayıtlı kurtarma listesi yeniden denemek için kullanılabilir. Bilinmeyen dosyalar korunur; yükleyici sahibi olmayan yeni bir dosyanın üzerine yazmaz.

**Otomatik geri alma yoktur.** Kurulum başarısız olduğunda bazı dosyalar güncellenmiş olabilir. Bildirilen sorunu giderip kurulumu tekrarlayın; kurtarma listesini silmeyin. Yeni oluşturulan bir hizmet kurulamazsa yükleyici geri alma ister ve silme istenip istenmediğini veya nihai durumun bilinmediğini bildirir. Windows fiziksel silmeyi, hizmet durana ve açık tanıtıcılar kapanana kadar erteleyebilir.

Kurulum arka plan hizmetini başlatmaz, Windows'u yeniden başlatmaz, test imzalarını etkinleştirmez ve Güvenli Önyükleme'yi devre dışı bırakmaz.

## Katılımsız kurulum ve komut satırı seçenekleri

Katılımsız kurulumu yükseltilmiş bir PowerShell oturumundan çalıştırın. `/silent` ile kurulum `/acceptlicense` gerektirir, UAC'yi atlamaz ve `/launch=yes` verilse bile uygulamayı asla açmaz.

```powershell
$setup = Start-Process -FilePath .\9NS-Setup-1.5.4.exe -ArgumentList @(
    '/silent', '/acceptlicense', '/service=yes', '/driver=no',
    '/desktop=no', '/startmenu=yes'
) -Wait -PassThru
$setup.ExitCode
```

Desteklenen anahtarlar büyük/küçük harfe duyarsızdır ve tekrarlanamaz:

| Anahtar | Anlam / varsayılan |
| --- | --- |
| `/silent` | Kurulum arayüzünü çalıştırmadan yürüt. Kurulumda ayrıca `/acceptlicense` gerekir. |
| `/uninstall` | Kayıtlı yerel kurulumu kaldır. |
| `/repair` | Kayıtlı yerel kurulumu yeniden çıkararak onar. |
| `/keepdata=yes\|no` | Kaldırırken veri seçeneği; varsayılan `yes` (verileri koru). |
| `/acceptlicense` | Paketlenmiş AGPL v3 lisansını kabul et. |
| `/dir=<absolute folder>` | Var olan kayıtlı klasör veya yeni kurulumda `Program Files\9NS`. |
| `/log=<absolute file>` | Yeni bir UTF-8 günlük dosyası yaz. Üst dizini zaten var olmalıdır; var olan dosyanın üzerine yazılmaz. |
| `/desktop=yes\|no` | Masaüstü kısayolu. Varsayılan `yes`. |
| `/startmenu=yes\|no` | Başlat menüsü kısayolu. Varsayılan `yes`. |
| `/service=yes\|no` | Arka plan hizmetini kaydet. Varsayılan `no`. |
| `/driver=yes\|no` | DNS koruma sürücüsünü kur. Varsayılan `no`. |
| `/launch=yes\|no` | Kurulum bitince başlat. Varsayılan `yes` ve sessiz modda daima devre dışıdır. |
| `/help` veya `/?` | Seçenekleri göster. `/silent /help` pencere olmadan yardımı yazdırır. |

Boşluk içeren bağımsız değişkenin tamamını, örneğin `"/dir=C:\Program Files\9NS"` gibi tırnak içine alın.

Varsayılan olarak yükleyici, kurulum aşamalarını, ön kurulum hatalarını ve entegrasyon uyarılarını içeren benzersiz adlı `%TEMP%\9NS-Setup-<random>.log` dosyasını yazar. Tamamlama ekranı ve konsol çıktısı yolunu belirtir.

Kurulumcu çıkış kodları:

| Kod | Anlam |
| --- | --- |
| `0` | Başarılı. |
| `1` | Kurulum veya günlük hatası. |
| `2` | Geçersiz komut satırı. |
| `3` | Ön kurulum denetimi başarısız. |
| `4` | Ana dosyalar entegrasyon veya günlük uyarılarıyla kuruldu. Günlüğü kontrol edin; bu kod hizmet veya sürücü kurulumunu doğrulamaz. |
| `1602` | İptal edildi. |

`/uninstall` ve `/repair` birleştirilemez. Kurulum bileşen anahtarları `/uninstall` ile kabul edilmez; `/dir` kayıtlı kurulumdan farklı bir klasörü gösteremez. Sessiz kaldırma `/acceptlicense` gerektirmez.

## Kaldırma

Windows **Yüklü uygulamalar** (veya **Program ekle veya kaldır**) → **9NS** → **Kaldır** yolunu izleyin ya da kayıtlı klasörde `uninstall.exe /uninstall` çalıştırın. Yerel kaldırıcı yönetici yetkisi ister. Ayarları, günlükleri ve DNS yedekleme verilerini tutmak varsayılandır.

Kaldırıcı kayıtlı kurulumu ve geçerli bir sahiplik listesini gerektirir. Eksik veya okunamayan bir liste ön denetim hatasıdır; asla kurulum klasörünü özyinelemeli silme izni olarak yorumlanmaz.

Desteklenen çalışma verilerini de temizleyen örnek sessiz kaldırma:

```powershell
$remove = Start-Process -FilePath '.\uninstall.exe' -ArgumentList @(
    '/uninstall', '/silent', '/keepdata=no', '/log=C:\temp\9ns-uninstall.log'
) -Wait -PassThru
$remove.ExitCode
```

Günlüğün üst dizini zaten var olmalı ve günlük dosyası bulunmamalıdır. Sessiz bir Windows kaldırma komutu varsayılan olarak verileri korur.

Söküm kurulu GUI'yi durdurur, hizmetini durdurup siler, bekçisini bekler ve uygulama dosyalarını silmeden önce `9ns.exe --restore-dns` çalıştırır. Ardından sürücü hizmetini ve belirlenen sürücü paketini, ortak kısayolları, geçerli kullanıcının `HKCU\Software\9NS` anahtarını, listeye sahip dosyaları ve boş klasörleri işler. ARP kaydı yalnızca dosya silme başarılı olduktan sonra kaldırılır. Çalışan `uninstall.exe` için yeniden başlatmada silme gerekebilir; tamamlama raporu ve günlük bunu belirtir.

Bilinmeyen dosyalar ve kurulum kökündeki `config.json` her zaman korunur. `/keepdata=no` yalnızca korumalı çalışma dizini içindeki `config.json`, `system-dns-backup.json`, `service.log`, `9ns.log` ve tanınan günlük döndürmelerini siler. Boş olmayan bir klasör tutulur. Kayıtlı klasörün dışındaki taşınabilir bir kopya bilerek durdurulmaz.

DNS geri yükleme ve sürücü kaldırma hataları uyarı olarak bildirilir. Bağdaştırıcı DNS'inin ve sürücü durumunun temiz olduğunu varsaymadan önce günlüğü inceleyin. Başarısız bir dosya silme, yeniden deneme için ARP kaydını korur.

Kaldırıcı çıkış kodları:

| Kod | Anlam |
| --- | --- |
| `0` | Başarılı. |
| `1` | Kritik işlem veya günlük hatası. |
| `2` | Geçersiz bağımsız değişkenler. |
| `3` | Ön denetim hatası. |
| `4` | Uyarılar; günlüğü ve tamamlama raporunu inceleyin. |
| `1602` | İptal edildi. |

`uninstall.bat` yalnızca `uninstall.exe` yoksa acil durum yedeğidir. Yerel kaldırıcıya **eşdeğer değildir**: bağdaştırıcı DNS'ini geri yüklemez ve aynı temizlik veya günlük güvencelerini sağlamaz. Yönetici olarak çalıştırın ve bu yürütebilir dosya hâlâ mevcutken önce `9ns.exe --restore-dns` ile DNS'i geri yükleyin. Hizmet komut satırı işlemleri ayrıca modal iletişim kutularını gizlemek için `--quiet` kabul eder.

## Onarım

Kayıtlı kurulumdan `uninstall.exe /repair` veya `uninstall.exe /repair /silent` çalıştırın. Onarım kurulu süreçleri durdurur, bağdaştırıcı DNS'ini geri yükler ve paketlenmiş uygulama yükünü yeniden çıkarır. Kurtarma listesi ve kaldırıcı, yük değişimi önce kaydedilir.

Onarım `%ProgramData%\9NS` ayarlarına ve bilinmeyen dosyalara dokunmaz. Fabrika ayarlarına sıfırlama veya daha yeni bir sürüme yükseltme değildir. `/service=yes` ve `/driver=yes` gibi bileşen anahtarları seçili entegrasyonları yeniden kaydeder; seçilmeyen entegrasyonlar silinmez. Kurulum günlüğü ve çıkış kodu sözleşmesi geçerlidir. Onarım bir komut satırı kipidir; reklamı yapılan, MSI olmayan bir Windows Onar düğmesi değildir.

## Yerel yükleyiciyi derleme

MSYS2 UCRT64 kabuğundan önce taşınabilir paketi derleyin, ardından çalıştırın:

```bash
python scripts/package_windows.py
python scripts/create_setup.py
```

Kurulum oluşturucusu var olan taşınabilir ZIP dosyasını yeniden kullanır; bu yüzden uygulama değişikliklerinden sonra o ZIP'i yeniden derleyin. Bu sihirbaz ve komut satırı seçenekleri yerel yükleyiciye aittir; ayrı isteğe bağlı Inno Setup betiğine değil.
