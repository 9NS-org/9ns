<div align="center">

<img src="../../src/resources/9ns-mark.svg" alt="9NS" width="128" height="128">

# 9NS

**Erweiterter System-DNS-Client für Windows und Linux**

[English](../../README.md) · [العربية](README.ar.md) · **Deutsch** · [Español](README.es.md) · [فارسی](README.fa.md) · [Français](README.fr.md) · [हिन्दी](README.hi.md) · [Հայերեն](README.hy.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [Bahasa Melayu](README.ms.md) · [Русский](README.ru.md) · [Türkçe](README.tr.md) · [简体中文](README.zh_CN.md)

</div>

<div align="center">
  <img src="../Main.png" alt="9NS-Hauptfenster mit der Seitenleiste Logs, DNS und Settings und der DNS-Server-Tabelle" width="900">
</div>

## Überblick

**9NS** ist DNS-Client, Proxy und Routing-Engine für Windows 10 und 11 (x64) sowie Linux (x86_64). Das Programm empfängt DNS-Anfragen des Systems am lokalen Port 53 und leitet sie über konfigurierbare Upstreams, verschlüsselte Transporte, Serverpools und Filterregeln weiter.

Die Anleitung [install.md](../install/install.de.md) beschreibt Installation, Updates, unbeaufsichtigte Einrichtung, Reparatur und Deinstallation.

## Funktionen

- **Verschlüsseltes DNS:** DNS over HTTPS (DoH), DoH over HTTP/3 (der Typ DoH3 wird gespeichert, aber noch nicht umgesetzt), DNS over TLS (DoT), DNS over QUIC (DoQ), DNSCrypt und Oblivious DoH (ODoH); einfaches DNS ist ebenfalls verfügbar.
- **Resolver-Auswahl:** Konfigurieren Sie Upstream-Server und Pools nach Failover, schnellstem Server, Round-Robin oder Zufallsauswahl. Pro Upstream decken die EDNS-Optionen Payload-Größe, Client-Subnetz-Präfixe, NSID, Cookies und eigene Optionen ab.
- **Regeln und Filterung:** Leiten Sie Domains nach Muster und Abfragetyp weiter oder sperren Sie sie. Importieren Sie Hosts-Dateien und Sperrlisten.
- **DNSSEC:** Prüfen Sie sichere Upstream-Antworten; Ergebnisse werden als sicher, unsicher, ungültig oder unbestimmt gemeldet.
- **Datenschutz:** IPv4-/IPv6-Loopback, Schutz vor DNS-Lecks bei mehreren Netzwerkschnittstellen und ein Wächter, der DNS-Einstellungen der Adapter nach einem unerwarteten Herunterfahren wiederherstellen kann. Optionale DNS-Richtlinien fangen eingeschleuste DNS-Pakete ab, blockieren System-TCP-DNS und umgehen lokales DNS während der Captive-Portal-Anmeldung.
- **Abfragewerkzeuge:** Durchsuchen Sie den Live-Abfrageverlauf, untersuchen Sie dekodierte und rohe Paketdetails, suchen und filtern Sie Ergebnisse und prüfen Sie Antwortzeiten.
- **Resolver-Browser:** Suchen Sie öffentliche Resolver und Relays, messen Sie Latenzen, sortieren und filtern Sie Einträge und importieren Sie Markdown-, CSV- oder TXT-Listen. Importierte Listen ersetzen den angezeigten Katalog bis zur nächsten Aktualisierung aus dem Internet.
- **Optionale Integrationen:** Betreiben Sie einen Windows-Hintergrunddienst oder einen Linux-Systemd-Resolver, aktivieren Sie den DNS-Schutztreiber im Kernel oder stellen Sie einen ausschließlich lokal erreichbaren SOCKS/HTTP-CONNECT-Weiterleitungs-Proxy bereit.
- **[Personal DNS Servers](../dnsserver/SERVER.md):** Richten Sie einen Linux-Resolver über SSH ein und verwalten Sie ihn.
- **DNS Checker:** Geben Sie bei laufender 9NS-Engine eine URL oder einen Hostnamen ein.

[features.md](../features/features.de.md) erläutert Protokolle, Bedienelemente, Listenimport und Einschränkungen des Proxys.

## Voraussetzungen

### Windows

- Windows 10 oder 11, 64-Bit-x64.
- Administratorrechte zum Ausführen der Anwendung, da sie lokale DNS- und Adaptereinstellungen verwaltet.
- Der optionale Kerneltreiber erfordert das Windows Driver Kit und ein vertrauenswürdiges Signaturzertifikat oder eine Konfiguration für Testsignaturen.

### Linux

- Eine x86_64-Distribution mit systemd (Debian, Ubuntu, Fedora und RHEL sind die qualifizierten Ziele).
- Qt 6.12.1, OpenSSL 3 mit QUIC und HPKE, libsodium, libcurl und libsystemd.
- Administratorrechte zum Ausführen des mitgelieferten `9ns.service` auf Port 53. Die Desktop-App läuft als normaler Benutzer und zeigt eine Vorschau auf Port 1053.

## Kompilieren

Führen Sie die folgenden Befehle in einer MSYS2-UCRT64-Shell aus. Sie benötigen CMake, Ninja, Qt 6.12.1, GCC 16.2.x, C++26, OpenSSL, libsodium, libssh und nlohmann-json:

```bash
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR="$(cygpath -m "$MSYSTEM_PREFIX")"
cmake --build build-win
```

Unter Linux bauen Sie nativ mit CMake, Ninja und derselben festgelegten Toolchain:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

Erstellen Sie `9ns_1.5.7_amd64.deb` oder `9ns-1.5.7.x86_64.rpm` mit `-DNS9_FORMAT=DEB` bzw. `-DNS9_FORMAT=RPM` und `cpack`. Die vollständige Toolchain-Festlegung und die Paketierungsregeln stehen in [CONTRIBUTING.md](../../CONTRIBUTING.md).

Unter Linux ist [`scripts/setup-mxe-cross.sh`](../../scripts/setup-mxe-cross.sh) für einen nativen Build nicht mehr erforderlich; das Skript bleibt für den Cross-Build der Windows-Binärdatei unter Linux erhalten. Build-, Test- und Paketierungsdetails stehen in [CONTRIBUTING.md](../../CONTRIBUTING.md).

## Konfiguration

Unter Windows liegt die Anwendungskonfiguration in `%ProgramData%\9NS\config.json`. Unter Linux ist das Dienstprofil `/etc/9ns/config.json` und die Desktop-Vorschau `~/.config/9ns/config.json`. Optionale Proxy-Einstellungen und ein vollständiges Beispiel sind in [`src/config/config.example.json`](../../src/config/config.example.json) dokumentiert.

### Erster Start und DNS-Einstellungen

Schließen Sie den Assistenten für den ersten Start ab, damit `"First start wizard": true` in `config.json` gespeichert wird. Bei Abbruch bleibt die Datei unverändert und der Assistent erscheint beim nächsten Start erneut. Existiert bereits eine Konfiguration ohne diese Markierung, fragt 9NS vor dem Ersetzen. Speichern und Starten der Engine sind getrennte Entscheidungen. Der Assistent legt eine bearbeitbare **Standard**-Regel an, die zunächst als Sammelregel (`*`) greift und den aktuellen Standardserver oder -pool verwendet. Sie bleibt zuletzt und kann in der Regeln-Oberfläche nicht gelöscht werden; neue Regeln werden darüber eingefügt.

Unter **Einstellungen → DNS → Validierung & Diagnose** ist **Testhostname** (`test_hostname`) standardmäßig `example.com`. Die getesteten Server erhalten diesen Namen, wählen Sie also einen öffentlichen Hostnamen. **Gleichzeitige Serverprüfungen** (`concurrent_server_checks`) sind standardmäßig 10 (Bereich 1–64). Im Browser für öffentliche Resolver warten Prüfungen oberhalb dieses Limits auf einen freien Slot. Speichern Sie vor neuen manuellen Tests; diese Einstellungen steuern nicht die automatischen Schnellster-Pool-Prüfungen.

Die Gruppe **DNS-Schutz** enthält vier optionale Einstellungen (alle standardmäßig `false`):

- `clear_dns_cache_on_change` leert den Antwort-Cache des laufenden Desktop-Resolvers und versucht, den Windows-DNS-Client-Cache zu leeren, nachdem eine geänderte Konfiguration gespeichert, importiert oder neu geladen wurde. Entwürfe, fehlgeschlagene Schreibvorgänge und Speicherungen ohne Änderung leeren keinen der beiden Caches. Der Windows-Dienst hat einen eigenen Cache und liest gespeicherte Einstellungen beim Neustart.
- `intercept_injected_dns` erzwingt UDP-Port 53 über 9NS, damit Filter von Dritten kein DNS zu entfernten Resolvern einschleusen können. Durchgesetzt vom optionalen NineNsFlt-Kernel-DNS-Guard.
- `block_system_dns_tcp` blockiert einfaches DNS über TCP vom Systemresolver zu Nicht-Loopback-Zielen. Loopback bleibt erlaubt. Ebenfalls vom NineNsFlt-Treiber durchgesetzt.
- `captive_portal_and_local_bypass` erkennt Captive Portals und leitet lokale Namen (und Portal-Anmeldeverkehr) bis zu fünf Minuten pro Portalsitzung an den DNS des Adapters.

**Einstellungen → Allgemein → Abfrageprotokoll** enthält benutzerspezifische Anzeigeeinstellungen (Abfrageprotokoll ein-/ausblenden und ein Standard-Statusfilter). Sie werden in den Benutzereinstellungen gespeichert, nicht in `config.json`.

Der Resolver-Browser synchronisiert sich mit dem offiziellen [DNSCrypt-Repository für öffentliche Resolver und Relays](https://github.com/DNSCrypt/dnscrypt-resolvers). Benutzerimporte akzeptieren Markdown (`.md`/`.markdown`), CSV und TXT bis 8 MiB; jeder Eintrag muss einen gültigen `sdns://`-Stamp enthalten.

## Installation und Deinstallation

Unter Windows unterstützen der native Setup-Assistent (`9NS-Setup-1.5.7.exe`) und das MSI-Paket (`9NS-Setup-1.5.7.msi`) Installation, Aktualisierung, Reparatur und Deinstallation. Zusätzlich wird ein portables ZIP (`9ns-windows-x64.zip`) veröffentlicht.

Unter Linux installieren Sie das Distributionspaket mit `sudo apt install ./9ns_1.5.7_amd64.deb` oder `sudo dnf install ./9ns-1.5.7.x86_64.rpm`. Das Paket enthält die Desktop-App (`/usr/bin/9ns`), den Headless-Resolver (`/usr/libexec/9ns/9nsd`) und zwei systemd-Units. Bei der Installation wird nichts aktiviert oder gestartet: Erstellen Sie `/etc/9ns/config.json` aus der Beispieldatei in `/usr/share/9ns/config.json` und führen Sie dann `sudo systemctl enable --now 9ns.service` aus. Der separate `9ns-dns.service` ist optional und zeigt den Host-DNS auf den Resolver.

Voraussetzungen, Kommandozeilenoptionen, Datenaufbewahrung und Wiederherstellung beschreibt [install.md](../install/install.de.md).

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
