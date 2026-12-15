<div align="center">

<img src="../../src/resources/9ns-mark.svg" alt="9NS" width="128" height="128">

# 9NS

**Erweiterter DNS-Client für Windows**

[English](../../README.md) · [العربية](README.ar.md) · **Deutsch** · [Español](README.es.md) · [فارسی](README.fa.md) · [Français](README.fr.md) · [हिन्दी](README.hi.md) · [Հայերեն](README.hy.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [Bahasa Melayu](README.ms.md) · [Русский](README.ru.md) · [Türkçe](README.tr.md) · [简体中文](README.zh_CN.md)

</div>

## Überblick

**9NS** ist DNS-Client, Proxy und Router für Windows 10 und 11 (x64). Das Programm empfängt DNS-Anfragen des Systems am lokalen Port 53 und leitet sie je nach Filterregeln über die gewählten Protokolle an einzelne Server oder Servergruppen weiter.

Die Anleitung [install.md](../install/install.de.md) beschreibt Installation, Updates, unbeaufsichtigte Einrichtung, Reparatur und Deinstallation.

## Funktionen

- Nutzen Sie verschlüsseltes DNS über DoH, DoT, DoQ, DNSCrypt oder ODoH sowie unverschlüsseltes DNS.
- Wählen Sie Server und Gruppen nach Antwortzeit, im Wechsel oder zufällig aus oder lassen Sie bei Ausfällen einen Ersatzserver übernehmen.
- Leiten Sie Anfragen nach Domainmuster und Abfragetyp weiter oder sperren Sie sie. Importieren Sie Hosts-Dateien und Sperrlisten.
- Prüfen Sie Antworten mit DNSSEC. Die Ergebnisse werden als sicher, unsicher, ungültig oder unbestimmt eingestuft.
- Nutzen Sie IPv4- und IPv6-Loopback und reduzieren Sie DNS-Lecks bei mehreren Netzwerkschnittstellen. Ein Wächter kann nach einem Absturz die DNS-Einstellungen der Adapter wiederherstellen.
- Durchsuchen und filtern Sie das Live-Protokoll und prüfen Sie Antwortzeiten sowie rohe und dekodierte Pakete.
- Suchen, sortieren und filtern Sie öffentliche Resolver und Relays und messen Sie die Latenz. Importierte Listen ersetzen den angezeigten Katalog bis zur nächsten Aktualisierung aus dem Internet.
- Optional können Sie einen Windows-Dienst, einen DNS-Schutztreiber im Kernel oder einen ausschließlich lokal erreichbaren SOCKS/HTTP-CONNECT-Proxy einsetzen.

[features.md](../features/features.md) erläutert Protokolle, Bedienelemente, Listenimport und Einschränkungen des Proxys.

## Voraussetzungen

- Windows 10 oder 11 (x64).
- Administratorrechte zur Verwaltung der lokalen DNS- und Adaptereinstellungen.
- Für den optionalen Kerneltreiber benötigen Sie das Windows Driver Kit und ein vertrauenswürdiges Signaturzertifikat oder eine Konfiguration für Testsignaturen.

## Kompilieren

Führen Sie die folgenden Befehle im Projektverzeichnis in einer MSYS2-UCRT64-Shell aus. Sie benötigen CMake, Ninja, Qt 6.12.1, GCC 16.2.x, C++26, OpenSSL, libsodium, nlohmann-json.

```bash
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR="$(cygpath -m "$MSYSTEM_PREFIX")"
cmake --build build-win
```

Unter Linux erstellt [scripts/setup-mxe-cross.sh](../../scripts/setup-mxe-cross.sh) die Qt-Abhängigkeiten mit MXE, kompiliert Anwendung und Tests für Windows und führt CTest unter Wine aus. Hinweise zu Build, Tests und Paketierung finden Sie in [CONTRIBUTING.md](../../CONTRIBUTING.md).

## Konfiguration

Die Konfiguration liegt in `%ProgramData%\9NS\config.json`. Ein vollständiges Beispiel mit optionalen Proxy-Einstellungen finden Sie in [src/config/config.example.json](../../src/config/config.example.json).

Beim ersten Start speichert der Assistent die Konfiguration, bevor er fragt, ob die DNS-Engine gestartet werden soll. Er legt eine bearbeitbare Standardregel an, die immer am Ende der Liste bleibt. In den DNS-Einstellungen können Sie den Hostnamen für manuelle Tests und die Anzahl gleichzeitiger Serverprüfungen festlegen.

Der Resolver-Browser synchronisiert sich mit dem offiziellen Verzeichnis öffentlicher Resolver und Relays von [DNSCrypt](https://github.com/DNSCrypt/dnscrypt-resolvers). Er importiert Markdown-Dateien (`.md` oder `.markdown`), CSV und TXT bis 8 MiB. Jeder Eintrag muss einen gültigen `sdns://`-Stamp enthalten.

## Installation und Deinstallation

Der Assistent und das Kommandozeilenprogramm unterstützen Installation, Aktualisierung, Reparatur und Deinstallation. Voraussetzungen, Optionen, Datenaufbewahrung und Wiederherstellung beschreibt [install.md](../install/install.de.md).

## Spenden

9NS ist kostenlos und quelloffen. Mit einer Bitcoin-Spende unterstützen Sie die Wartung.

**BTC (Native SegWit / bech32)**

```
bc1qe0fg8qsc6n7ffke22qz38727e0nxnersq0en2u
```

Die Adresse finden Sie auch unter **Über 9NS** und über **Spenden** im Browser für öffentliche Resolver.

---

## Lizenz

9NS steht unter der GNU Affero General Public License v3.0. Einzelheiten finden Sie in [LICENSE](../../LICENSE).
