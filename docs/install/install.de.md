# Installation, Aktualisierung, Reparatur und Deinstallation

[English](install.md) · [العربية](install.ar.md) · **Deutsch** · [Español](install.es.md) · [فارسی](install.fa.md) · [Français](install.fr.md) · [हिन्दी](install.hi.md) · [Հայերեն](install.hy.md) · [日本語](install.ja.md) · [한국어](install.ko.md) · [Bahasa Melayu](install.ms.md) · [Русский](install.ru.md) · [Türkçe](install.tr.md) · [简体中文](install.zh_CN.md)

[9NS · README](../readme/README.de.md)

Diese Anleitung gilt für `9NS-Setup-1.5.1.exe`, das native Windows-Installationsprogramm für alle Benutzer. Das optionale Inno-Setup-Skript hat eigene Optionen.

## Voraussetzungen

- Windows 10 oder 11 (x64).
- Administratorrechte. Das Programm fordert die Erhöhung der Rechte an.
- Der optionale DNS-Schutztreiber muss die Windows-Signaturanforderungen erfüllen. Aktivieren Sie Testsignaturen nur, wenn Sie die Sicherheitsrisiken verstehen und akzeptieren.

Das Programm prüft Windows und x64, das mitgelieferte `tar.exe`, Ziel, Berechtigungen, freien Speicherplatz sowie laufende 9NS-Prozesse und Dienste.

## Installation

1. Starten Sie `9NS-Setup-1.5.1.exe` und lesen Sie die Lizenz.
2. Wählen Sie **Typical** für die Vorgaben oder **Custom** für Zielordner und Komponenten.
3. Prüfen Sie Ihre Auswahl und warten Sie auf den Abschluss. 9NS startet nur, wenn Sie bei aktivierter Startoption auf **Finish** klicken.

Der Assistent beim ersten Start der App ist vom Installationsprogramm getrennt. Beim Abschließen speichert er die Konfiguration. Danach entscheiden Sie, ob die DNS-Engine gestartet werden soll. Ein Abbruch lässt die Konfigurationsdatei unverändert. Vor dem Ersetzen einer älteren Konfiguration ohne Abschlussmarkierung fragt die App nach.

Bei Neuinstallationen sind Verknüpfungen auf dem Desktop und im Startmenü vorausgewählt. Dienst und Treiber sind optional. Der Treiber erfordert eine kompatible signierte Version oder einen entsprechend eingerichteten Testrechner.

### Bestehende Installation aktualisieren

Beenden Sie 9NS über das Symbol im Infobereich und stoppen Sie den Dienst regulär, damit die DNS-Einstellungen der Adapter wiederhergestellt werden. Stoppen Sie vor einer Treiberneuinstallation `NineNsFlt`. Das normale Setup beendet keine laufenden Anwendungen oder Dienste.

Registrierte Installationen werden am bisherigen Ort aktualisiert. Einstellungen und DNS-Sicherungen in `%ProgramData%\9NS` sowie `config.json` im Stamm des Installationsordners bleiben erhalten. Bereits installierte, abgewählte Komponenten bleiben bestehen. Beim Aktualisieren des Dienstpfads bleiben Konto, Start- und Wiederherstellungseinstellungen erhalten. Neue Dienste starten beim nächsten Windows-Start.

### Fehler und Wiederherstellung

Vor dem Dateiaustausch vermerkt das Programm die vorgesehenen Dateien im Wiederherstellungsmanifest. So können Sie die Installation auch dann wiederholen, wenn `9ns.exe` noch fehlt. Fremde Dateien bleiben erhalten, auch neu hinzugekommene.

Es gibt **kein automatisches Zurücksetzen**. Dateien können bereits aktualisiert sein. Beheben Sie den Fehler, behalten Sie das Manifest und starten Sie das Setup erneut. Scheitert die Einrichtung eines neuen Dienstes, fordert das Programm dessen Entfernung an und meldet, ob die Löschung angefordert wurde oder der Zustand unklar ist. Windows kann bis zum Dienstende und Schließen aller Handles warten.

Das Setup startet weder den Dienst noch Windows neu. Es aktiviert keine Testsignaturen und deaktiviert Secure Boot nicht.

## Unbeaufsichtigte Installation und Befehlszeile

Starten Sie PowerShell als Administrator. Die Installation mit `/silent` erfordert `/acceptlicense`. Die Benutzerkontensteuerung bleibt aktiv und die App startet auch bei `/launch=yes` nicht.

```powershell
$setup = Start-Process -FilePath .\9NS-Setup-1.5.1.exe -ArgumentList @(
    '/silent', '/acceptlicense', '/service=yes', '/driver=no',
    '/desktop=no', '/startmenu=yes'
) -Wait -PassThru
$setup.ExitCode
```

Groß- und Kleinschreibung spielen keine Rolle. Geben Sie jede Option nur einmal an.

| Option | Bedeutung |
| --- | --- |
| `/silent` | Ohne Oberfläche installieren. Die Installation erfordert `/acceptlicense`. |
| `/uninstall` | Registrierte Installation entfernen. |
| `/repair` | Dateien der registrierten Installation erneut entpacken. |
| `/keepdata=yes\|no` | Daten beim Entfernen behalten. (Standard `yes`) |
| `/acceptlicense` | Mitgelieferte AGPL v3 akzeptieren. |
| `/dir=<absolute folder>` | Registrierter Ordner, bei Neuinstallation `Program Files\9NS`. |
| `/log=<absolute file>` | Neues UTF-8-Protokoll in einem bestehenden Verzeichnis erstellen. Keine Datei wird überschrieben. |
| `/desktop=yes\|no` | Desktopverknüpfung (Standard `yes`) |
| `/startmenu=yes\|no` | Startmenüeintrag (Standard `yes`) |
| `/service=yes\|no` | Dienst registrieren (Standard `no`) |
| `/driver=yes\|no` | DNS-Schutztreiber installieren (Standard `no`) |
| `/launch=yes\|no` | App nach Abschluss starten. Im stillen Modus immer deaktiviert. (Standard `yes`) |
| `/help`, `/?` | Hilfe anzeigen. `/silent /help` gibt sie ohne Dialog aus. |

Setzen Sie Argumente mit Leerzeichen vollständig in Anführungszeichen, etwa `"/dir=C:\Program Files\9NS"`.

Standardmäßig protokolliert `%TEMP%\9NS-Setup-<random>.log` die einzelnen Phasen, Vorprüfungsfehler und Integrationswarnungen. Der eindeutige Pfad erscheint am Ende und in der Konsole.

### Exitcodes bei der Installation

| Code | Bedeutung |
| --- | --- |
| `0` | Erfolg |
| `1` | Installation oder Protokollierung fehlgeschlagen |
| `2` | Ungültige Befehlszeile |
| `3` | Vorprüfung fehlgeschlagen |
| `4` | Kerndateien installiert. Prüfen Sie die Warnungen im Protokoll. Dienst und Treiber sind nicht bestätigt. |
| `1602` | Abgebrochen |

Kombinieren Sie `/uninstall` weder mit `/repair` noch mit Komponentenoptionen. `/dir` muss dem registrierten Ordner entsprechen. Die stille Deinstallation erfordert kein `/acceptlicense`.

## Deinstallation

Wählen Sie in Windows **Installierte Apps** oder **Programme hinzufügen oder entfernen** → **9NS** → **Deinstallieren** oder führen Sie `uninstall.exe /uninstall` im registrierten Ordner aus. Administratorrechte sind erforderlich. Einstellungen, Protokolle und DNS-Sicherungen bleiben standardmäßig erhalten.

Registrierung und gültiges Dateimanifest sind erforderlich. Fehlt das Manifest oder ist es unlesbar, bricht die Vorprüfung ab. Der Ordner wird nicht rekursiv gelöscht.

Dieses Beispiel entfernt auch die unterstützten Laufzeitdaten.

```powershell
$remove = Start-Process -FilePath '.\uninstall.exe' -ArgumentList @(
    '/uninstall', '/silent', '/keepdata=no', '/log=C:\temp\9ns-uninstall.log'
) -Wait -PassThru
$remove.ExitCode
```

Der Protokollordner muss vorhanden sein, die Datei darf noch nicht existieren. Die stille Windows-Deinstallation behält Daten standardmäßig bei.

Das Programm beendet die installierte Oberfläche, stoppt und entfernt den Dienst, wartet auf den Wächter und führt vor dem Entfernen der Dateien `9ns.exe --restore-dns` aus. Es bereinigt Treiberdienst, erkanntes Treiberpaket, gemeinsame Verknüpfungen, `HKCU\Software\9NS` des aktuellen Benutzers, erfasste Dateien und leere Ordner. Der Windows-Programmeintrag (ARP) entfällt erst nach erfolgreicher Dateilöschung. Bericht und Protokoll zeigen an, ob `uninstall.exe` erst beim Neustart gelöscht wird.

Fremde Dateien und `config.json` im Installationsstamm bleiben immer erhalten. `/keepdata=no` entfernt im geschützten Datenordner nur `config.json`, `system-dns-backup.json`, `service.log`, `9ns.log` und bekannte rotierte Protokolle. Nicht leere Ordner bleiben erhalten. Portable Kopien außerhalb des registrierten Ordners werden nicht gezielt beendet.

Prüfen Sie bei Warnungen zur DNS-Wiederherstellung oder Treiberentfernung das Protokoll. Schlägt die Dateilöschung fehl, bleibt der ARP-Eintrag für einen erneuten Versuch bestehen.

### Exitcodes bei der Deinstallation

| Code | Bedeutung |
| --- | --- |
| `0` | Erfolg |
| `1` | Schwerer Vorgangs- oder Protokollfehler |
| `2` | Ungültige Argumente |
| `3` | Vorprüfung fehlgeschlagen |
| `4` | Warnungen. Bericht und Protokoll prüfen. |
| `1602` | Abgebrochen |

Verwenden Sie `uninstall.bat` nur im Notfall, falls `uninstall.exe` fehlt. Es stellt das Adapter-DNS nicht wieder her und bietet geringere Bereinigungs- und Protokollgarantien. Führen Sie zuerst `9ns.exe --restore-dns` aus, solange die Datei verfügbar ist, dann das Skript mit Administratorrechten. Dienstbefehle akzeptieren `--quiet` zum Unterdrücken modaler Dialoge.

## Reparatur

Führen Sie im registrierten Ordner `uninstall.exe /repair` oder `uninstall.exe /repair /silent` aus. Die Reparatur beendet installierte Prozesse, stellt das Adapter-DNS wieder her und entpackt die mitgelieferten Dateien erneut. Manifest und Deinstallationsprogramm werden vor dem Austausch gespeichert.

Einstellungen in `%ProgramData%\9NS` und fremde Dateien bleiben erhalten. Version und Benutzereinstellungen werden nicht zurückgesetzt. `/service=yes` und `/driver=yes` registrieren Komponenten erneut. Abgewählte bleiben installiert. Es gelten Protokoll und Exitcodes der Installation. Die native Reparatur erfolgt per Befehlszeile. Windows zeigt dafür außerhalb von MSI keine Reparaturschaltfläche an.

## Installationsprogramm erstellen

Erstellen Sie in MSYS2 UCRT64 zuerst das portable Paket und dann das Installationsprogramm.

```bash
python scripts/package_windows.py
python scripts/create_setup.py
```

Der Generator verwendet vorhandene ZIP-Dateien weiter. Erstellen Sie das Archiv nach Änderungen neu. Die Optionen gelten nur für den nativen Installer. Inno Setup verwendet ein separates Skript.
