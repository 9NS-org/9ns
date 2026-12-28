# 9NS – Funktionsreferenz

[English](features.md) · [العربية](features.ar.md) · **Deutsch** · [Español](features.es.md) · [فارسی](features.fa.md) · [Français](features.fr.md) · [हिन्दी](features.hi.md) · [Հայերեն](features.hy.md) · [日本語](features.ja.md) · [한국어](features.ko.md) · [Bahasa Melayu](features.ms.md) · [Русский](features.ru.md) · [Türkçe](features.tr.md) · [简体中文](features.zh_CN.md)

9NS ist ein System-DNS-Client, Proxy und Routing-Engine für Windows und Linux. Er lauscht auf dem lokalen Port 53 auf System-DNS-Verkehr und leitet Anfragen über konfigurierte Upstreams, Pools, Regeln und optionale Sicherheitsintegrationen weiter. Diese Seite beschreibt die wichtigsten Funktionen der Anwendung; eine Projektübersicht bietet [README.md](../../README.md), Anweisungen zu Installation, Reparatur und Entfernung stehen in [install.md](../install/install.de.md).

## DNS-Protokolle und Resolver-Stamps

9NS unterstützt diese Upstream-Protokolle:

- **Einfaches DNS:** Traditionelles UDP und TCP auf Port 53 mit Fallback- und Timeout-Steuerung.
- **DNS over HTTPS (DoH):** Verschlüsseltes DNS über HTTP/2. Konfigurierbare Bootstrap-IPs vermeiden eine DNS-Bootstrap-Abhängigkeit, wenn ein Resolver über einen Hostnamen erreicht wird.
- **DNS over HTTPS 3 (DoH3):** DoH über HTTP/3. Der Typ `doh3` wird validiert und gespeichert, meldet aber „not implemented in this build“, bis ein HTTP/3-Client ausgeliefert wird; verwenden Sie bis dahin `doh` oder `doq`.
- **DNS over TLS (DoT):** TLS über TCP-Port 853 mit Server Name Indication (SNI) und Verifikation über den Plattform-Truststore.
- **DNSCrypt v2:** Authentifiziertes, verschlüsseltes DNS mit DNSCrypt v2.
- **Anonymisiertes DNSCrypt:** Zweistufiges DNSCrypt-Routing über Relays. DNS-Stamps verwenden die Protokollkennung `0x81`.
- **Oblivious DoH (ODoH):** HPKE-verschlüsselte Anfragen über ODoH-Relays, sodass Ziel und Relay das Wissen über Client und Anfrage aufteilen. Stamps verwenden die Kennung `0x85`; direkter Betrieb zum Ziel wird ebenfalls unterstützt, sofern konfiguriert.
- **DNS over QUIC (DoQ):** QUIC-Streams über UDP-Port 853 mit TLS 1.3 und ALPN `doq`.

DNS-Stamps (`sdns://`) können über die unterstützten verschlüsselten Protokolle importiert und dekodiert werden. Die Resolver-Protokollinformationen werden aus dem Stamp abgeleitet.

## Upstreams, Pools und Lastverteilung

Konfigurieren Sie einzelne Upstream-Server, gruppieren Sie sie in Pools und wählen Sie ein Standardziel. Pool-Strategien:

- **Failover:** Server in Prioritätsreihenfolge versuchen und bei Ausfall zum nächsten wechseln.
- **Schnellster:** Den Server mit der geringsten gemessenen Round-Trip-Latenz bevorzugen.
- **Round Robin:** Anfragen gleichmäßig auf gesunde Mitglieder verteilen.
- **Zufällig:** Zufällig unter aktiven Pool-Mitgliedern auswählen.

Die Reiter **DNS-Server** und **Pools** unterstützen Inline-Upstream-Tests und Pool-Verwaltung. Beide Tabellen teilen sich eine Kontrollkästchen-Spalte mit dreiwertigem „Alle auswählen“-Kopf, typisiertem Sortieren und Größenänderung der Spalten, deren Breiten und Reihenfolge gespeichert werden. Die Auswahl ist an stabile Fach-IDs gebunden und übersteht Sortierungen und Neuaufbau. Sammel-**Löschen** (mit Bestätigung, abhängigkeitsbewusster Übersprungliste und Ergebnisbericht) steht in beiden Tabellen zur Verfügung. Sammel-**Testen** gibt es in der Tabelle **DNS-Server** (Fortschritt pro Zeile, erhaltene Auswahl und eine Zusammenfassung, die jeden Fehler benennt). Manuelle Tests hier, im Servereditor und im Browser für öffentliche Resolver senden eine A-Abfrage für den **Testhostnamen**. Legen Sie ihn unter **Einstellungen → DNS → Validierung & Diagnose** fest (`test_hostname`; Standard `example.com`). Verwenden Sie einen öffentlichen DNS-Namen ohne abschließenden Punkt. **Gleichzeitige Serverprüfungen** (`concurrent_server_checks`) begrenzt, wie viele Browser-Prüfungen gleichzeitig laufen: standardmäßig 10, konfigurierbar von 1 bis 64. Zusätzliche Prüfungen werden eingereiht statt übersprungen. Speichern Sie die Einstellungen vor dem Test. Automatische **Schnellster**-Pool-Prüfungen verwenden weiterhin `example.com` und berücksichtigen nicht das manuelle Parallelitätslimit.

### EDNS-Optionen pro Upstream

Jeder DNS-Server kann eigene EDNS-Einstellungen tragen (JSON-Schlüssel `edns`):

- **EDNS-Optionen aktivieren** (`enabled`) — schaltet den Block für diesen Upstream ein.
- **UDP-Payload-Größe** (`payload_size`) — 512–4096, Standard 1232.
- **Client-Subnetz (ECS)** (`client_subnet`) — mit IPv4-Präfixlänge 0–32 (Standard 24) und IPv6-Präfixlänge 0–128 (Standard 56).
- **NSID** (`nsid`) — fordert die Server-Identitätsoption an.
- **Cookies** (`cookies`) — aktiviert DNS-Cookies.
- **Eigene Optionen** (`options`) — eine Liste von Einträgen `{ "code": 1–65535, "hex": "..." }`.

Die Validierung verwirft Payload-Größen außerhalb 512–4096, Präfixlängen außerhalb ihrer Bereiche, Optionscodes außerhalb 1–65535, doppelte Optionscodes und eigene Codes, die mit den dedizierten Schaltern NSID (3), ECS (8) oder Cookie (10) kollidieren. EDNS-Payload-Größe und Optionen gehen in den Schlüssel des Antwort-Caches ein.

## Regeln, Hosts-Dateien und Filterung

Die Regel-Engine wertet Regeln der Reihe nach aus und verwendet die erste passende Regel. Muster unterstützen Platzhalter wie `*.example.com`, `*` und `ad*.domain.org`; im Regeleditor trennen Sie Hostnamen durch Semikolons oder Zeilenumbrüche.

Regeln können nach DNS-Abfragetyp (z. B. A, AAAA, PTR oder ANY) eingeschränkt werden. Der Loopback-Proxy unterstützt keine an Netzwerkschnittstellen gebundenen Regeln. Aktionen:

- **Verarbeiten:** Die Anfrage an einen gewählten Upstream oder Pool weiterleiten.
- **Blockieren:** NXDOMAIN, eine Null-IP (`0.0.0.0` oder `::`), REFUSED zurückgeben oder die Anfrage still verwerfen.
- **Umgehen:** Direkt über den System-Netzwerkadapter statt über den konfigurierten Proxy-Pfad auflösen.
- **Lokal:** Eine konfigurierte statische IPv4- oder IPv6-Adresse zurückgeben.

Dateien im Hosts-Format und Blocklisten können in den Regel-Workflow importiert werden.

Der Abschluss des Assistenten für den ersten Start erzeugt eine **Standard**-Regel am Ende. Sie greift zunächst für `*` und verwendet den globalen Standardserver oder -pool. Sie können die Regel bearbeiten und ein explizites Ziel wählen, aber in der Regeln-Oberfläche weder löschen noch verschieben. Neue Regeln, auch solche aus dem Abfrageprotokoll, werden darüber eingefügt. Im JSON speichert der Assistent `"First start wizard": true` und markiert die letzte Regel mit `"is_default_rule": true`. Fehlt einer abgeschlossenen Konfiguration eine markierte Regel, fügt 9NS beim Laden der Datei eine hinzu.

## DNSSEC-Validierung

Für unterstützte sichere Upstream-Antworten validiert 9NS das Authenticated Data (AD)-Bit und prüft die RRSIG-Gültigkeit anhand von Beginn- und Ablaufzeit. Ergebnisse werden als **Sicher**, **Unsicher**, **Bogus** oder **Unbestimmt** gemeldet. Bogus-Antworten werden als SERVFAIL zurückgegeben, um Antworten, die die Validierung nicht bestehen, nicht zu akzeptieren.

## Datenschutz, Adapter-DNS und Wiederherstellung

9NS konfiguriert Dual-Stack-Loopback-DNS-Adressen (`127.0.0.1` und `::1`) auf aktiven Netzwerkadaptern und mindert Windows-Multihomed-DNS-Leaks durch Verwaltung der Richtlinie `DisableSmartNameResolution`.

Ein isolierter Watchdog zur Absturzwiederherstellung überwacht den Haupt-Proxy und kann nach einem unerwarteten Beenden die ursprünglichen Adapter-DNS-Einstellungen wiederherstellen. Die Anwendung bietet außerdem einen expliziten DNS-Wiederherstellungsbefehl: `9ns.exe --restore-dns`.

## DNS-Richtlinienoptionen

**Einstellungen → DNS → DNS-Schutz** enthält vier optionale Einstellungen (alle standardmäßig `false`). Die erste ist ein Cache-Verhalten; die anderen drei sind Windows-spezifische Richtlinienoptionen:

- **DNS-Cache leeren, wenn die Konfiguration gespeichert wird** (`clear_dns_cache_on_change`) — leert den Antwort-Cache des laufenden Desktop-Resolvers und versucht, den Windows-DNS-Client-Cache zu leeren, nachdem eine geänderte Konfiguration gespeichert, importiert oder neu geladen wurde.
- **Von Filtern Dritter eingeschleuste DNS-Pakete abfangen** (`intercept_injected_dns`) — erzwingt UDP-Port 53 über 9NS, damit Filter kein DNS zu entfernten Resolvern einschleusen können. Durchgesetzt vom optionalen NineNsFlt-Kernel-DNS-Guard-Treiber.
- **Einfaches DNS über TCP vom Systemresolver blockieren** (`block_system_dns_tcp`) — blockiert TCP-Port 53 zu Nicht-Loopback-Zielen (Loopback ist ausgenommen, damit 9NS selbst weiterarbeitet). Ebenfalls vom NineNsFlt-Treiber durchgesetzt.
- **Captive Portals erkennen und lokales DNS umgehen** (`captive_portal_and_local_bypass`) — lokale Namen und während der Portalanmeldung auch andere DNS-Anfragen gehen bis zu fünf Minuten pro Portalsitzung an den DNS-Server des aktiven Adapters (unverschlüsselt), ohne konfigurierte Upstreams oder den Antwort-Cache anzutasten.

## Oberfläche und Diagnose

Die Hauptnavigation ist eine einklappbare Seitenleiste mit drei Zielen: **Logs**, **DNS** und **Einstellungen**. Der Umschalter wechselt zwischen Symbol+Titel und nur Symbolen und wird über Sitzungen hinweg gemerkt. Jedes Ziel fasst verwandte Arbeit hinter Formularreitern zusammen. Tastenkürzel springen direkt zu einem Reiter (`Ctrl+1`–`Ctrl+6`):

| Kürzel | Ziel | Reiter |
| --- | --- | --- |
| `Ctrl+1` | Logs | Abfrageprotokoll |
| `Ctrl+2` | DNS | DNS-Server |
| `Ctrl+3` | DNS | Pools |
| `Ctrl+4` | DNS | Regeln |
| `Ctrl+5` | Einstellungen | (aktueller Einstellungen-Reiter) |
| `Ctrl+6` | Logs | Systemprotokoll |

- **[Personal DNS Servers](../dnsserver/SERVER.md):** Richten Sie einen Linux-Resolver über SSH ein und verwalten Sie ihn.
- **DNS Checker:** Geben Sie bei laufender 9NS-Engine eine URL oder einen Hostnamen ein. Exportieren Sie die Antworten als CSV. PTR-Abfragen verwenden die Adressen aus den A- und AAAA-Antworten.
- **Logs → Abfrageprotokoll:** Begrenzter Abfrageverlauf mit Domänensuche (`Ctrl+F`), Statusfilter, numerischer Latenzsortierung und Kontextmenüaktionen zum Blockieren, Umgehen oder Inspizieren. Die Anzeige des Protokolls und der Standard-Statusfilter lassen sich unter **Einstellungen → Allgemein → Abfrageprotokoll** ändern.
- **Logs → Systemprotokoll:** Die letzten 5.000 Diagnosemeldungen mit Ctrl+F durchsuchen, nach Stufe filtern und passende Einträge kopieren. Nach oben scrollen pausiert das automatische Scrollen; **Neueste** setzt es fort. **Protokoll leeren** löscht nur den Verlauf im Arbeitsspeicher.
- **DNS → DNS-Server:** Upstream-Resolver, Standardziel und Inline-Latenztests. Auswahl per Kontrollkästchen mit dreiwertigem „Alle auswählen“-Kopf, Sammellöschen (beide Tabellen) und Sammeltest (Server) mit Ergebnis pro Zeile sowie EDNS- und DoH3-Optionen pro Server. **Öffentliche Resolver** öffnet den Browser für Suche, Benchmark und Import.
- **DNS → Pools:** Gruppen von DNS-Servern mit Failover-, Schnellster-, Round-Robin- oder Zufallsstrategie. Pool-Mitglieder nach Name oder Protokoll suchen sowie alle Mitglieder gleichzeitig auswählen oder abwählen.
- **DNS → Regeln:** Routing- und Blockierungsregeln mit First-Match-Auswertung und Tastatur-Neuordnung.
- **Einstellungen:** Vier Reiter — *Allgemein* (Sprache, Hintergrundbetrieb, Protokollierung, Anzeige des Abfrageprotokolls), *DNS* (gegliedert in *Listener & Cache*, *Systemintegration*, *DNS-Schutz* und *Validierung & Diagnose*), *Proxies* (lokaler Weiterleitungs-Proxy und ausgehender DNS-Proxy) und *Windows-Dienst*.

Die Statusleiste zeigt laufende Abfragesummen, blockierte Abfragen, Abfragen pro Sekunde und die Cache-Trefferquote.

Der DNS-Abfrageinspektor trennt Ereigniszusammenfassung, Anfrage und Antwort. Er zeigt dekodierte Felder – darunter CNAME-Ziele, MX-Präferenz und -Austausch sowie SRV-Priorität, -Gewicht, -Port und -Ziel – neben Roh-Hexadezimaldaten. Fehlende und fehlerhafte Paketabschnitte werden ausdrücklich benannt. Benutzer können dekodierte Felder durchsuchen sowie Paket-Hex-, ASCII- und Offset-Zeilen filtern; die Hex-Filterung ist entprellt und hebt den ersten Treffer in jeder sichtbaren Zeile hervor.

## Browser für öffentliche Resolver und Relays

Der Browser synchronisiert mit dem offiziellen [DNSCrypt-Resolvers-Repository](https://github.com/DNSCrypt/dnscrypt-resolvers), einschließlich öffentlicher Resolver, Relays, ODoH-Server und ODoH-Relays. Er unterstützt die Suche nach Name, Land und Protokoll, Fähigkeitsfilter für DNSSEC, keine Protokolle und keinen Filter sowie Live-RTT-Benchmarking. Klicken Sie auf eine Zeile oder ihr Kontrollkästchen, um sie auszuwählen, oder verwenden Sie Ctrl/Shift-Klick für Mehrfachauswahl. Die Latenz wird standardmäßig numerisch sortiert und mit farblichen Schwellenwerten angezeigt.

Benutzer können Resolver- oder Relay-Listen aus Markdown- (`.md` oder `.markdown`), CSV- und TXT-Dateien bis 8 MiB importieren. Importe ersetzen den aktuell angezeigten Katalog; **Vom Web aktualisieren** stellt die integrierte Repository-Liste wieder her. Einträge mit fehlerhaften Stamps werden im Browser als **Ungültig** markiert, und das Importieren eines ungültigen Stamps in die Resolver-Konfiguration wird abgelehnt. Relay-Stamps werden nicht als eigenständige Resolver-Upstreams akzeptiert. Der Browser unterstützt außerdem den Ein-Klick-Serverimport und das Erzeugen von Server-Pools.

Der Importer akzeptiert Erweiterungen ohne Beachtung der Groß-/Kleinschreibung, mit oder ohne führenden Punkt, und entfernt eine führende UTF-8-Byte-Reihenfolgemarke. Markdown-Einträge verwenden `##`-Überschriften und einen Stamp in einer eigenen Zeile. CSV erkennt normalisierte Kopfzeilennamen (Groß-/Kleinschreibung, Leerzeichen, Unterstriche und Bindestriche werden ignoriert), darunter `stamp` und Aliase wie `sdns` oder `resolverstamp`; Zeilen ohne Kopfzeile werden ebenfalls akzeptiert, wenn ein Feld mit `sdns://` beginnt. CSV-Felder in Anführungszeichen können Kommas, doppelte Anführungszeichen und Zeilenumbrüche enthalten. Optionale Fähigkeitsfelder und Beschreibungen können DNSSEC-, No-Log- und Nicht-Filternd-Flags liefern. TXT-Dateien ignorieren leere Zeilen und Zeilen, die mit `#` oder `//` beginnen; ein Stamp kann allein oder nach einem Eintragsnamen stehen. Eine TXT-Datei mit Markdown-`##`-Überschriften wird als Markdown geparst.

Lese- und Parsefehler verwenden stabile `ListErrorCode`-Werte, statt dass die UI englische Diagnosetexte abgleichen muss. Die Codes unterscheiden das 8-MiB-Größenlimit, leere Eingabe, Lesefehler, einen Lesevorgang ohne Fortschritt, ein nicht abgeschlossenes CSV-Feld in Anführungszeichen, keine Einträge und eine nicht unterstützte Erweiterung. Die UI lokalisiert diese bekannten Zustände und behält vom Betriebssystem gelieferte Lesedetails als Ergänzungstext bei. Dateiöffnungsfehler von `QFile::open()` zeigen weiterhin direkt Qts `errorString()` an; sie werden noch nicht über diese Enum klassifiziert.

## Windows-Hintergrunddienst

9NS kann als Windows-Hintergrunddienst laufen, wenn kein Benutzer angemeldet ist. Dienstbefehle:

```cmd
9ns.exe --install-service
9ns.exe --uninstall-service
9ns.exe --start-service
9ns.exe --stop-service
9ns.exe --enable-service-autostart
9ns.exe --disable-service-autostart
9ns.exe --service
```

Das Deaktivieren des automatischen Starts ändert den Dienst auf „Manuell“; es stoppt keinen bereits laufenden Dienst und verhindert keinen späteren expliziten Start. Start- und Stoppbefehle warten, bis der Dienststeuerungs-Manager den angeforderten Zustand bestätigt. Zu Installationskomponenten und Dienst-Upgrade-Verhalten siehe [install.md](../install/install.de.md).

## Linux-Resolver-Daemon und systemd-Units

Unter Linux enthält das Paket einen Headless-Resolver (`9nsd`) und zwei systemd-Units. Bei der Paketinstallation wird nichts aktiviert oder gestartet.

- **`9ns.service`** führt `9nsd` als dynamischen unprivilegierten Benutzer mit `CAP_NET_BIND_SERVICE` aus und liest `/etc/9ns/config.json` über einen systemd-Credential. Validieren Sie ein Profil mit `9nsd --check /etc/9ns/config.json`.
- **`9ns-dns.service`** ist optional und zeigt den Host-DNS auf den Resolver, indem er `/etc/9ns/dns-override.conf` schreibt. Er fasst keine Datei an, die er nicht selbst erstellt hat; stoppen Sie ihn, um das frühere Resolver-Verhalten wiederherzustellen.

Die Desktop-Anwendung schreibt ihre eigene Vorschau-Konfiguration nach `~/.config/9ns/config.json` und lauscht auf Port 1053, kollidiert also nie mit dem Dienst. Nur `system_dns: true` im Dienstprofil fordert System-Routing an.

## Optionaler Kernel-DNS-Guard-Treiber

Der NineNsFlt-Callout-Treiber der Windows Filtering Platform blockiert DNS-Verkehr (UDP/TCP Port 53) zu Nicht-Loopback-Adressen und erzwingt die DNS-Auflösung über 9NS auf Kernel-Ebene. Er ist im portablen Paket und im nativen Installer enthalten, aber optional. Er wird als Kernel-Dienst installiert, der vom Basis-Filtermodul (BFE) abhängt.

Der Treiber ist standardmäßig testsigniert. Verwenden Sie ihn nur auf einem Testrechner mit aktiviertem Testsignierungsmodus und vertrauen Sie dem zum Signieren des Pakets verwendeten Zertifikat, oder verwenden Sie ein vertrauenswürdiges Codesignatur-Zertifikat. Solange der Guard aktiv ist, blockiert er auch den eigenen Klartext-DNS-Upstream-Verkehr von 9NS; verwenden Sie stattdessen einen verschlüsselten Upstream wie DoH, DoT, DoQ, ODoH oder DNSCrypt.

## Lokaler Weiterleitungs-Proxy

Der optionale lokale Weiterleitungs-Proxy akzeptiert **SOCKS5**, **SOCKS4/4a** und **HTTP CONNECT** auf einem automatisch erkennenden TCP-Port. Er lauscht nur auf Loopback (`127.0.0.1` und, falls verfügbar, `::1`), ist standardmäßig deaktiviert und funktioniert im GUI- und im Dienstmodus. Der Standardport ist `1080`; Einstellungen werden beim nächsten Engine-Start wirksam. Ein belegter Proxy-Port wird protokolliert, ohne DNS zu stoppen.

Verwenden Sie die SOCKS5-Remote-Hostnamenauflösung (oft `socks5h` genannt) oder SOCKS4a, um Hostnamen durch 9NS statt durch den Client auflösen zu lassen. Diese Lookups folgen den normalen DNS-Regeln, dem Cache, den Pools und der DNSSEC-Pipeline und erscheinen im Abfrageprotokoll. Blockierungsregeln lehnen Verbindungen ab; lokale Regeln verwenden die konfigurierte statische Adresse. Eine Umgehungsregel umgeht die DNS-Auflösung für Weiterleitungsziele nicht, und numerische Adressen können einen bereits vom Client aufgelösten Hostnamen nicht wiederherstellen.

Optionale Benutzername/Passwort-Authentifizierung unterstützt SOCKS5 und HTTP Basic; beide Anmeldedaten müssen zusammen konfiguriert werden. SOCKS4/4a wird abgelehnt, wenn Authentifizierung aktiviert ist. Anmeldedaten werden in der geschützten Konfigurationsdatei gespeichert, aber nicht separat verschlüsselt. Der Proxy unterstützt TCP-CONNECT-Tunnel und – wenn **Auch einfache HTTP-Anfragen weiterleiten** aktiviert ist (Standard, `allow_plain_http`) – die Weiterleitung einfacher HTTP-Anfragen in absoluter Form. Er unterstützt weder SOCKS BIND noch UDP ASSOCIATE. Verbindungen sind auf 128 begrenzt, mit 120 Sekunden Leerlauf-Timeout für die Weiterleitung.

## Ausgehender DNS-Upstream-Proxy

Der separate Konfigurationsblock `upstream_proxy` leitet unterstützte **DNS-Upstream-Transporte** durch einen HTTP-CONNECT- oder SOCKS5-Proxy. Er leitet keine Anwendungsverbindungen, die vom lokalen Weiterleitungs-Proxy angenommen werden, durch den ausgehenden Proxy.

Port `0` wählt `1080` für SOCKS5 oder `8080` für HTTP. DoH und ODoH verwenden WinHTTP und erfordern einen HTTP-Proxy, keinen SOCKS5; das Pinnen von Bootstrap-IPs entfällt, da der Proxy das Ziel erreicht. Einfaches DNS verwendet bei Proxynutzung TCP, DoT einen Tunnel. Nicht unterstützte Kombinationen werden abgelehnt, statt stillschweigend auf direktes DNS zurückzufallen, und ein DNS-Abfragefehler löst keinen Direktverbindungs-Fallback aus. Der Proxy-Hostname selbst kann vom System außerhalb des Tunnels aufgelöst werden. DoQ- und DNSCrypt-Upstreams werden mit einem Upstream-Proxy nicht unterstützt.

## Konfiguration

Unter Windows wird die Konfiguration in `%ProgramData%\9NS\config.json` gespeichert. Unter Linux liegt das Dienstprofil unter `/etc/9ns/config.json` und die Desktop-Vorschau unter `~/.config/9ns/config.json`. Die optionalen Blöcke `forward_proxy` und `upstream_proxy` sind standardmäßig deaktiviert; ihr Weglassen bewahrt das reine DNS-Verhalten. Ein vollständiges Beispiel finden Sie in [`src/config/config.example.json`](../../src/config/config.example.json).
