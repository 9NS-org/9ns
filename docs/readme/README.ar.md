<div align="center">

<img src="../../src/resources/9ns-mark.svg" alt="9NS" width="128" height="128">

# 9NS

**عميل DNS متقدم لنظام Windows**

[English](../../README.md) · **العربية** · [Deutsch](README.de.md) · [Español](README.es.md) · [فارسی](README.fa.md) · [Français](README.fr.md) · [हिन्दी](README.hi.md) · [Հայերեն](README.hy.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [Bahasa Melayu](README.ms.md) · [Русский](README.ru.md) · [Türkçe](README.tr.md) · [简体中文](README.zh_CN.md)

</div>

<div dir="rtl" lang="ar">

## نظرة عامة

يعمل **9NS** كعميل ووكيل ومحرك توجيه لطلبات DNS على Windows 10 و11 بمعمارية x64. يستقبل طلبات النظام على المنفذ المحلي 53 ويوجهها إلى خوادم أو مجموعات تختارها وفق قواعد التصفية، مع إمكانية تشفير الاتصال.

راجع [install.md](../install/install.ar.md) للتثبيت والترقية والتثبيت غير التفاعلي والإصلاح والإزالة.

## الميزات

- استخدم بروتوكولات DoH وDoT وDoQ وDNSCrypt وODoH المشفرة أو DNS العادي.
- اختر خوادم DNS ومجموعاتها حسب سرعة الاستجابة أو بالتناوب أو عشوائيًا، أو انتقل تلقائيًا إلى خادم احتياطي عند الفشل.
- وجّه النطاقات أو احظرها حسب النمط ونوع الاستعلام وواجهة الشبكة. يمكنك استيراد ملفات hosts وقوائم الحظر.
- تحقق من ردود الخوادم باستخدام DNSSEC واعرض حالة كل رد، سواء كان آمنًا أو غير آمن أو غير صالح أو غير محدد.
- استخدم واجهة الاسترجاع المحلية مع IPv4 وIPv6 وقلّل تسرب DNS عند تعدد واجهات الشبكة. يمكن للمراقب استعادة إعدادات DNS للمحوّل بعد توقف مفاجئ.
- ابحث في سجل الاستعلامات المباشر وصفّه وافحص الحزم الخام والمحللة ووقت الاستجابة.
- ابحث عن محلّلات DNS والمرحّلات العامة وقس زمن الاستجابة ورتّب النتائج وصفّها. تحل القائمة المستوردة محل القائمة المعروضة حتى التحديث التالي من الويب.
- يمكنك تشغيل خدمة Windows في الخلفية أو تفعيل برنامج تشغيل لحماية DNS على مستوى النواة أو تشغيل وكيل تمرير SOCKS/HTTP CONNECT يستمع على واجهة الاسترجاع المحلية فقط.

يوضح [features.md](../features/features.md) تفاصيل البروتوكولات وأدوات الواجهة واستيراد القوائم وقيود الوكيل.

## المتطلبات

- نظام Windows 10 أو 11 بمعمارية x64.
- صلاحيات المسؤول لإدارة DNS المحلي وإعدادات محوّل الشبكة.
- يتطلب برنامج التشغيل الاختياري حزمة Windows Driver Kit وشهادة توقيع موثوقة أو إعداد التوقيع التجريبي.

## بناء التطبيق

نفّذ الأوامر التالية من جذر المشروع في بيئة MSYS2 UCRT64 بعد تثبيت CMake وNinja وQt 6.12.1 وGCC 16.2.x وC++26 وOpenSSL وlibsodium وnlohmann-json.

</div>

```bash
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR="$(cygpath -m "$MSYSTEM_PREFIX")"
cmake --build build-win
```

<div dir="rtl" lang="ar">

على Linux، يبني البرنامج النصي [scripts/setup-mxe-cross.sh](../../scripts/setup-mxe-cross.sh) تبعيات Qt باستخدام MXE، ويترجم التطبيق والاختبارات لنظام Windows ويشغّل CTest عبر Wine. راجع [CONTRIBUTING.md](../../CONTRIBUTING.md) للبناء والاختبار والتحزيم.

## الإعدادات

تُحفظ الإعدادات في `%ProgramData%\9NS\config.json`. يعرض [src/config/config.example.json](../../src/config/config.example.json) مثالًا كاملًا يشمل خيارات الوكيل.

يتزامن المتصفح مع مستودع [DNSCrypt](https://github.com/DNSCrypt/dnscrypt-resolvers) الرسمي للمحلّلات والمرحّلات العامة. يمكنك استيراد ملفات Markdown بامتداد `.md` أو `.markdown` وملفات CSV وTXT حتى 8 MiB. يجب أن يتضمن كل سجل بصمة `sdns://` صالحة.

## التثبيت والإزالة

يدعم معالج التثبيت وأداة سطر الأوامر التثبيت والترقية والإصلاح والإزالة. راجع [install.md](../install/install.ar.md) للمتطلبات وخيارات الأوامر وسياسة الاحتفاظ بالبيانات والاسترداد.

## التبرع

برنامج 9NS مجاني ومفتوح المصدر. يمكنك دعم صيانته بالتبرع بعملة بيتكوين.

**BTC (Native SegWit / bech32)**

</div>

```
bc1qe0fg8qsc6n7ffke22qz38727e0nxnersq0en2u
```

<div dir="rtl" lang="ar">

يتوفر العنوان نفسه ضمن **حول 9NS** ومن زر **تبرع** في متصفح المحلّلات العامة.

---

## الترخيص

يخضع 9NS لترخيص GNU Affero General Public License v3.0. راجع [LICENSE](../../LICENSE) للتفاصيل.

</div>
