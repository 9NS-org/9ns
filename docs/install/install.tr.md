# Kurulum, yükseltme, onarım ve kaldırma

[English](install.md) · [العربية](install.ar.md) · [Deutsch](install.de.md) · [Español](install.es.md) · [فارسی](install.fa.md) · [Français](install.fr.md) · [हिन्दी](install.hi.md) · [Հայերեն](install.hy.md) · [日本語](install.ja.md) · [한국어](install.ko.md) · [Bahasa Melayu](install.ms.md) · [Русский](install.ru.md) · **Türkçe** · [简体中文](install.zh_CN.md)

[9NS · README](../readme/README.tr.md)

Bu kılavuz tüm Windows kullanıcıları için yerel `9NS-Setup-1.5.4.exe` yükleyicisini kapsar. İsteğe bağlı Inno Setup betiğinin sihirbazı ve seçenekleri ayrıdır.

## Gereksinimler

- Windows 10 veya 11 (x64).
- Yükleyici yönetici yetkisi ister.
- İsteğe bağlı DNS koruma sürücüsü Windows imza koşullarını karşılamalıdır. Test imzalarını yalnızca riskleri anlayıp kabul ediyorsanız etkinleştirin.

Windows ve x64 uyumu, sistemdeki `tar.exe`, hedef, izinler, boş alan ve çalışan 9NS süreçleri ile hizmetleri denetlenir.

## Kurulum

1. `9NS-Setup-1.5.4.exe` dosyasını çalıştırıp lisansı okuyun.
2. Varsayılanlar için **Typical**, klasör ve bileşen seçimi için **Custom** seçeneğini kullanın.
3. Seçimleri kontrol edip bekleyin. Uygulama yalnızca başlatma seçiliyken **Finish** düğmesine tıklarsanız açılır.

Uygulamanın ilk çalıştırma sihirbazı yükleyiciden ayrıdır. Sihirbaz tamamlandığında yapılandırma kaydedilir; DNS motorunu başlatıp başlatmamayı daha sonra seçebilirsiniz. İptal etmek dosyayı değiştirmez. Uygulama, tamamlanma işareti olmayan eski bir yapılandırmayı değiştirmeden önce onay ister.

Yeni kurulumda masaüstü ve Başlat kısayolları seçilidir. Hizmet ve sürücü seçili değildir. Sürücü için uyumlu imzalı sürüm veya yapılandırılmış test bilgisayarı gerekir.

### Yükseltme

Bağdaştırıcı DNS ayarlarını geri yüklemek için bildirim alanından 9NS’i kapatın ve hizmeti normal şekilde durdurun. Sürücüyü yeniden kurmadan önce `NineNsFlt` hizmetini durdurun. Normal kurulum çalışan süreçleri sonlandırmaz.

Kayıtlı klasör yerinde güncellenir. `%ProgramData%\9NS` içindeki ayarlar ve DNS yedekleri ile kurulum kökündeki `config.json` korunur. Seçimi kaldırılan bileşenler kalır. Hizmet yolu değişirken hesap, başlangıç ve kurtarma ayarları korunur. Yeni hizmet Windows yeniden başladığında çalışır.

### Hatalar ve kurtarma

Dosyalar değiştirilmeden önce kurtarma listesine kaydedilir. `9ns.exe` henüz kopyalanmasa bile yeniden deneyebilirsiniz. Yeni eklenenler dahil listede olmayan dosyalar korunur.

**Otomatik geri alma yoktur.** Bazı dosyalar güncellenmiş olabilir. Listeyi saklayın, sorunu giderip kurulumu tekrarlayın. Yeni hizmet kurulamazsa yükleyici işlemi geri almayı dener ve silme isteğini veya durumun belirsiz olduğunu bildirir. Windows hizmet durana ve açık tanıtıcılar kapanana kadar bekleyebilir.

Kurulum hizmeti başlatmaz, Windows’u yeniden başlatmaz, test imzalarını açmaz ve Güvenli Önyükleme’yi kapatmaz.

## Katılımsız kurulum ve komut satırı

PowerShell’i yönetici olarak açın. `/silent` ile kurulum `/acceptlicense` gerektirir. UAC etkin kalır ve `/launch=yes` verilse bile uygulama açılmaz.

```powershell
$setup = Start-Process -FilePath .\9NS-Setup-1.5.4.exe -ArgumentList @(
    '/silent', '/acceptlicense', '/service=yes', '/driver=no',
    '/desktop=no', '/startmenu=yes'
) -Wait -PassThru
$setup.ExitCode
```

Seçenekler büyük küçük harfe duyarsızdır ve tekrarlanamaz.

| Seçenek | İşlev |
| --- | --- |
| `/silent` | Arayüzü gizle. Kurulumda `/acceptlicense` gerekir. |
| `/uninstall` | Kayıtlı kurulumu kaldır. |
| `/repair` | Dosyaları yeniden çıkararak onar. |
| `/keepdata=yes\|no` | Kaldırırken verileri koru. (Varsayılan `yes`) |
| `/acceptlicense` | AGPL v3 lisansını kabul et. |
| `/dir=<absolute folder>` | Kayıtlı klasör veya yeni kurulumda `Program Files\9NS`. |
| `/log=<absolute file>` | Mevcut klasörde yeni UTF-8 günlüğü oluştur. Var olan dosya korunur. |
| `/desktop=yes\|no` | Masaüstü kısayolu. (Varsayılan `yes`) |
| `/startmenu=yes\|no` | Başlat kısayolu. (Varsayılan `yes`) |
| `/service=yes\|no` | Arka plan hizmetini kaydet. (Varsayılan `no`) |
| `/driver=yes\|no` | DNS koruma sürücüsünü kur. (Varsayılan `no`) |
| `/launch=yes\|no` | Bitince başlat. Sessiz modda daima kapalıdır. (Varsayılan `yes`) |
| `/help`, `/?` | Yardımı göster. `/silent /help` pencere açmadan yazar. |

Boşluk içeren bağımsız değişkenin tamamını `"/dir=C:\Program Files\9NS"` örneğindeki gibi tırnak içine alın.

Benzersiz `%TEMP%\9NS-Setup-<random>.log` günlüğü aşamaları, ön denetim hatalarını ve bileşen uyarılarını kaydeder. Yolu son ekranda ve konsolda görünür.

### Kurulum çıkış kodları

| Kod | İşlev |
| --- | --- |
| `0` | Başarılı |
| `1` | Kurulum veya günlük hatası |
| `2` | Geçersiz komut |
| `3` | Ön denetim başarısız |
| `4` | Ana dosyalar kuruldu ancak bileşen veya günlük uyarıları var. Hizmet ve sürücü için günlüğü kontrol edin. |
| `1602` | İptal edildi |

`/uninstall` ile `/repair` veya bileşen seçeneklerini kullanmayın. `/dir` kayıtlı klasörle eşleşmelidir. Sessiz kaldırmada `/acceptlicense` gerekmez.

## Kaldırma

**Yüklü uygulamalar** veya **Program ekle veya kaldır** → **9NS** → **Kaldır** yolunu izleyin ya da kayıtlı klasörde `uninstall.exe /uninstall` çalıştırın. Yönetici yetkisi istenir. Ayarlar, günlükler ve DNS yedekleri varsayılan olarak korunur.

Kurulum kaydı ve geçerli dosya listesi gerekir. Liste yoksa veya okunamazsa denetim başarısız olur ve klasör topluca silinmez.

Bu örnek desteklenen çalışma verilerini de siler.

```powershell
$remove = Start-Process -FilePath '.\uninstall.exe' -ArgumentList @(
    '/uninstall', '/silent', '/keepdata=no', '/log=C:\temp\9ns-uninstall.log'
) -Wait -PassThru
$remove.ExitCode
```

Günlük klasörü mevcut, dosya yeni olmalıdır. Windows sessiz kaldırmada verileri varsayılan olarak korur.

Kurulu arayüz kapatılır, hizmet durdurulup silinir, izleyici beklenir ve dosyalar silinmeden `9ns.exe --restore-dns` çalıştırılır. Sürücü hizmeti ve belirlenen paketi, ortak kısayollar, geçerli kullanıcının `HKCU\Software\9NS` anahtarı, listedeki dosyalar ve boş klasörler temizlenir. Program kaydı (ARP) yalnızca dosyalar başarıyla silinince kaldırılır. Rapor ve günlük `uninstall.exe` için yeniden başlatma gerekip gerekmediğini gösterir.

Bilinmeyen dosyalar ve kurulum kökündeki `config.json` korunur. `/keepdata=no` yalnızca korumalı veri klasöründeki `config.json`, `system-dns-backup.json`, `service.log`, `9ns.log` ve tanınan günlük arşivlerini siler. Dolu klasörler kalır. Başka klasörlerdeki taşınabilir kopyalar hedef alınmaz.

DNS geri yükleme veya sürücü kaldırma uyarılarında günlüğü inceleyin. Dosya silinemezse ARP kaydı yeniden denemek için tutulur.

### Kaldırma çıkış kodları

| Kod | İşlev |
| --- | --- |
| `0` | Başarılı |
| `1` | Ciddi işlem veya günlük hatası |
| `2` | Geçersiz parametreler |
| `3` | Ön denetim başarısız |
| `4` | Uyarılar var. Günlüğü ve raporu inceleyin. |
| `1602` | İptal edildi |

`uninstall.bat` yalnızca `uninstall.exe` yoksa acil durumlarda kullanılır. DNS ayarlarını geri yüklemez ve temizleme ile kayıt güvenceleri sınırlıdır. Önce mümkünken `9ns.exe --restore-dns` komutunu, sonra betiği yönetici olarak çalıştırın. Hizmet komutlarında `--quiet` iletişim kutularını gizler.

## Onarım

Kayıtlı klasörde `uninstall.exe /repair` veya `uninstall.exe /repair /silent` çalıştırın. Onarım süreçleri durdurur, bağdaştırıcı DNS ayarlarını geri yükler, kurtarma listesini ve kaldırıcıyı kaydedip dosyaları yeniden çıkarır.

`%ProgramData%\9NS` ayarları, bilinmeyen dosyalar ve sürüm korunur. `/service=yes` ve `/driver=yes` seçili bileşenleri yeniden kaydeder, diğerleri kalır. Kurulum günlüğü ve çıkış kodları geçerlidir. Bu yerel onarım komut satırından yapılır. Windows’ta MSI onarım düğmesi yoktur.

## Yerel yükleyiciyi oluşturma

MSYS2 UCRT64 ortamında önce taşınabilir paketi sonra yükleyiciyi oluşturun.

```bash
python scripts/package_windows.py
python scripts/create_setup.py
```

Oluşturucu mevcut ZIP dosyasını kullanır. Uygulama değişince ZIP dosyasını yeniden oluşturun. Bu seçenekler yerel yükleyiciye aittir. Inno Setup ayrı bir betik kullanır.
