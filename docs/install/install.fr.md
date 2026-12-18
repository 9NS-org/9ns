# Installer, mettre à jour, réparer et désinstaller 9NS

[English](install.md) · [العربية](install.ar.md) · [Deutsch](install.de.md) · [Español](install.es.md) · [فارسی](install.fa.md) · **Français** · [हिन्दी](install.hi.md) · [Հայերեն](install.hy.md) · [日本語](install.ja.md) · [한국어](install.ko.md) · [Bahasa Melayu](install.ms.md) · [Русский](install.ru.md) · [Türkçe](install.tr.md) · [简体中文](install.zh_CN.md)

[9NS · README](../readme/README.fr.md)

Ce guide concerne le programme Windows natif pour tous les utilisateurs `9NS-Setup-1.5.4.exe`, le paquet MSI `9NS-Setup-1.5.4.msi`, l’archive portable `9ns-windows-x64.zip`, ainsi que les paquets Linux natifs `9ns_1.5.4_amd64.deb`, `9ns-1.5.4.x86_64.rpm` et l’AppImage. L’assistant Windows et les options en ligne de commande sont distincts du script facultatif Inno Setup.

## Paquets Linux

Les paquets Debian et RPM installent le même contenu :

| Chemin | Rôle |
| --- | --- |
| `/usr/bin/9ns` | Application de bureau Qt, à exécuter en tant qu’utilisateur normal. |
| `/usr/libexec/9ns/9nsd` | Résolveur sans interface utilisé par `9ns.service`. |
| `/usr/libexec/9ns/9ns-dns` | Assistant facultatif de contournement du DNS de l’hôte, piloté par `9ns-dns.service`. |
| `/usr/lib/systemd/system/9ns.service` | Unité de résolution système. |
| `/usr/lib/systemd/system/9ns-dns.service` | Unité facultative qui oriente le DNS de l’hôte vers le résolveur. |
| `/usr/share/9ns/config.json` | Profil de service exemple. |
| `/usr/share/applications/9ns.desktop`, `/usr/share/icons/hicolor/scalable/apps/9ns.svg` | Entrée de bureau et icône. |
| `/usr/share/doc/9ns/copyright` | Texte de la licence AGPL-3.0. |

Installez avec `sudo apt install ./9ns_1.5.4_amd64.deb` ou `sudo dnf install ./9ns-1.5.4.x86_64.rpm`. L’installation n’active ni ne démarre une unité et ne touche jamais à `/etc/resolv.conf`.

### Configurer et démarrer le service système

```bash
sudo install -d -m 0700 /etc/9ns
sudo install -o root -g root -m 0600 /usr/share/9ns/config.json /etc/9ns/config.json
sudo systemctl enable --now 9ns.service
systemctl status 9ns.service
```

Le service s’exécute en tant qu’utilisateur dynamique non privilégié avec `CAP_NET_BIND_SERVICE`, lit le profil via un identifiant systemd et signale sa disponibilité à systemd. Il refuse de démarrer sans `/etc/9ns/config.json`. Vérifiez un profil sans rien démarrer avec `/usr/libexec/9ns/9nsd --check /etc/9ns/config.json`.

L’application de bureau écrit sa propre configuration d’aperçu dans `~/.config/9ns/config.json` et écoute sur le port 1053, sans jamais entrer en conflit avec le service. Seul `system_dns: true` dans le profil du service demande le routage système.

### DNS de l’hôte facultatif

`9ns-dns.service` est désactivé par défaut. Pour acheminer le DNS de l’hôte via 9NS :

```bash
sudo systemctl enable --now 9ns-dns.service
```

Il écrit `/etc/9ns/dns-override.conf` et refuse de toucher tout fichier qu’il n’a pas créé. Arrêtez-le pour restaurer le comportement précédent du résolveur.

### Mise à jour et suppression

```bash
sudo apt install ./9ns_1.5.4_amd64.deb   # ou : sudo dnf upgrade -y ./9ns-1.5.4.x86_64.rpm
sudo apt remove 9ns                        # ou : sudo dnf remove 9ns
```

Les mises à jour arrêtent le service avant de remplacer l’assistant et le laissent arrêté pour examen. La suppression arrête les deux unités, retire le contournement et laisse `/etc/9ns/` et `~/.config/9ns/` de l’application de bureau intacts.

### Autres artefacts Linux

Un AppImage (`9ns-1.5.4-x86_64.AppImage`) est aussi publié pour les distributions sans DEB/RPM correspondant. Rendez-le exécutable et lancez-le directement ; il n’est pas enregistré auprès de systemd. L’archive portable Windows `9ns-windows-x64.zip` est un artefact de compilation utilisé par le générateur de programme d’installation et pour le déploiement manuel ; pour un usage normal, préférez l’installateur natif.

## Programme d’installation Windows

Deux paquets natifs sont publiés : `9NS-Setup-1.5.4.exe` (l’assistant et l’outil en ligne de commande décrits ci-dessous) et `9NS-Setup-1.5.4.msi` (un enveloppeur MSI pour le déploiement en entreprise). Le MSI expose les propriétés `INSTALLSERVICE` et `INSTALLDRIVER` et suit les mêmes valeurs par défaut de composants que l’EXE. Préférez l’EXE pour les installations interactives et le MSI lorsque vos outils de déploiement l’exigent.

## Prérequis

- Windows 10 ou 11, 64 bits x64.
- Droits d’administration. Le programme demande l’élévation des privilèges.
- Le pilote facultatif de protection DNS doit respecter les règles de signature Windows. N’activez la signature de test que si vous comprenez et acceptez les risques.

Le programme vérifie Windows et x64, la présence de `tar.exe` fourni par Windows, la destination, les droits, l’espace libre et les processus et services 9NS actifs.

## Installation

1. Lancez `9NS-Setup-1.5.4.exe` et lisez la licence.
2. Choisissez **Typical** pour les réglages par défaut ou **Custom** pour sélectionner le dossier et les composants.
3. Vérifiez vos choix et patientez. L’application démarre uniquement si vous cliquez sur **Finish** avec l’option de lancement activée.

Une première installation crée par défaut des raccourcis sur le Bureau et dans le menu Démarrer. Le service et le pilote sont facultatifs et décochés. Le pilote nécessite une version signée compatible ou un poste de test configuré.

L’assistant de premier lancement de l’application est distinct du programme d’installation. Terminez-le pour enregistrer la configuration, puis choisissez de démarrer ou non le moteur DNS. Une annulation laisse le fichier intact. L’application demande confirmation avant de remplacer une ancienne configuration qui n’indique pas que l’assistant a été terminé.

### Mise à jour

Quittez 9NS depuis la zone de notification et arrêtez normalement le service pour rétablir le DNS des cartes réseau. Avant de réinstaller le pilote, arrêtez `NineNsFlt`. L’installation ordinaire ne force pas l’arrêt des applications et services.

La mise à jour conserve le dossier enregistré, les paramètres et sauvegardes DNS de `%ProgramData%\9NS` et le fichier `config.json` à la racine de l’installation. Les composants décochés restent installés. Modifier le chemin du service conserve son compte et ses paramètres de démarrage et de récupération. Un nouveau service démarre au prochain démarrage de Windows.

### Échec et récupération

Avant le remplacement, un manifeste de récupération répertorie les fichiers prévus. Il permet de réessayer même si `9ns.exe` manque encore. Les fichiers tiers, y compris les nouveaux, restent intacts.

**Aucun retour automatique à la version précédente**. Certains fichiers peuvent déjà avoir changé. Corrigez le problème et relancez l’installation en conservant le manifeste. En cas d’échec de création du service, le programme tente d’annuler l’opération et indique si la suppression a été demandée ou si l’état reste inconnu. Windows peut attendre l’arrêt du service et la fermeture des descripteurs.

Le programme ne démarre pas le service, ne redémarre pas Windows, n’active pas la signature de test et ne désactive pas le démarrage sécurisé.

## Installation sans assistance et options

Ouvrez PowerShell en tant qu’administrateur. Pour installer avec `/silent`, ajoutez `/acceptlicense`. Le contrôle UAC reste actif et l’application ne démarre jamais, même avec `/launch=yes`.

```powershell
$setup = Start-Process -FilePath .\9NS-Setup-1.5.4.exe -ArgumentList @(
    '/silent', '/acceptlicense', '/service=yes', '/driver=no',
    '/desktop=no', '/startmenu=yes'
) -Wait -PassThru
$setup.ExitCode
```

Chaque option est utilisable une seule fois, sans distinction de casse.

| Option | Fonction |
| --- | --- |
| `/silent` | Masquer l’interface. L’installation exige `/acceptlicense`. |
| `/uninstall` | Supprimer l’installation enregistrée. |
| `/repair` | Réparer en extrayant de nouveau les fichiers inclus. |
| `/keepdata=yes\|no` | Conserver les données à la désinstallation. (Par défaut `yes`) |
| `/acceptlicense` | Accepter la licence AGPL v3 fournie. |
| `/dir=<absolute folder>` | Dossier enregistré ou `Program Files\9NS` pour une première installation. |
| `/log=<absolute file>` | Créer un journal UTF-8 dans un dossier existant sans écraser de fichier. |
| `/desktop=yes\|no` | Raccourci sur le Bureau. (Par défaut `yes`) |
| `/startmenu=yes\|no` | Raccourci dans le menu Démarrer. (Par défaut `yes`) |
| `/service=yes\|no` | Enregistrer le service en arrière-plan. (Par défaut `no`) |
| `/driver=yes\|no` | Installer le pilote de protection DNS. (Par défaut `no`) |
| `/launch=yes\|no` | Lancer à la fin. Toujours désactivé en mode silencieux. (Par défaut `yes`) |
| `/help`, `/?` | Afficher l’aide. `/silent /help` l’imprime sans boîte de dialogue. |

Entourez de guillemets tout argument contenant des espaces, par exemple `"/dir=C:\Program Files\9NS"`.

Le journal par défaut `%TEMP%\9NS-Setup-<random>.log` porte un nom unique et consigne les étapes, les erreurs préalables et les avertissements d’intégration. Son chemin apparaît à la fin et dans la console.

### Codes de sortie de l’installation

| Code | Fonction |
| --- | --- |
| `0` | Succès |
| `1` | Échec de l’installation ou du journal |
| `2` | Commande incorrecte |
| `3` | Échec des vérifications préalables |
| `4` | Fichiers principaux installés avec avertissements d’intégration ou de journalisation. Vérifiez le journal pour le service et le pilote. |
| `1602` | Annulation |

Ne combinez pas `/uninstall` avec `/repair` ou les options des composants. `/dir` doit correspondre au dossier enregistré. La désinstallation silencieuse se passe de `/acceptlicense`.

## Désinstallation

Choisissez **Applications installées** ou **Ajouter ou supprimer des programmes** → **9NS** → **Désinstaller**, ou lancez `uninstall.exe /uninstall` dans le dossier enregistré. Les droits d’administration sont demandés. Les réglages, journaux et sauvegardes DNS sont conservés par défaut.

L’installation doit être enregistrée et son manifeste valide. Si ce fichier manque ou est illisible, la vérification échoue sans supprimer récursivement le dossier.

Cet exemple supprime également les données d’exécution prises en charge.

```powershell
$remove = Start-Process -FilePath '.\uninstall.exe' -ArgumentList @(
    '/uninstall', '/silent', '/keepdata=no', '/log=C:\temp\9ns-uninstall.log'
) -Wait -PassThru
$remove.ExitCode
```

Le dossier du journal doit exister et le fichier doit être nouveau. La désinstallation silencieuse de Windows conserve les données par défaut.

Le programme ferme l’interface installée, arrête et supprime le service, attend le processus de surveillance et exécute `9ns.exe --restore-dns` avant de retirer les fichiers. Il nettoie le service et le paquet identifié du pilote, les raccourcis partagés, la clé `HKCU\Software\9NS` de l’utilisateur actuel, les fichiers du manifeste et les dossiers vides. L’entrée de la liste des programmes (ARP) disparaît après la suppression réussie des fichiers. Le rapport et le journal précisent si `uninstall.exe` sera supprimé au redémarrage.

Les fichiers inconnus et `config.json` à la racine de l’installation sont toujours conservés. `/keepdata=no` supprime uniquement `config.json`, `system-dns-backup.json`, `service.log`, `9ns.log` et les archives de journaux reconnues du dossier protégé des données. Les dossiers non vides sont conservés. Aucune copie portable hors du dossier enregistré n’est arrêtée intentionnellement.

En cas d’avertissement sur la restauration du DNS ou le retrait du pilote, vérifiez le journal. Si la suppression des fichiers échoue, l’entrée ARP permet de réessayer.

### Codes de sortie de la désinstallation

| Code | Fonction |
| --- | --- |
| `0` | Succès |
| `1` | Échec grave de l’opération ou du journal |
| `2` | Arguments incorrects |
| `3` | Échec des vérifications |
| `4` | Avertissements. Consultez le journal et le rapport final. |
| `1602` | Annulation |

Réservez `uninstall.bat` aux urgences si `uninstall.exe` manque. Le script ne rétablit pas le DNS et offre moins de garanties de nettoyage et de journalisation. Exécutez `9ns.exe --restore-dns` tant que possible, puis le script en tant qu’administrateur. Les commandes de service acceptent `--quiet` pour masquer les fenêtres modales.

## Réparation

Lancez `uninstall.exe /repair` ou `uninstall.exe /repair /silent` dans le dossier enregistré. La réparation arrête les processus installés, rétablit le DNS des cartes et extrait les fichiers intégrés après avoir enregistré le manifeste et le programme de désinstallation.

La réparation conserve les réglages de `%ProgramData%\9NS`, les fichiers inconnus et la version actuelle. `/service=yes` et `/driver=yes` réenregistrent les composants choisis sans supprimer les autres. Le journal et les codes de l’installation s’appliquent. La réparation se lance en ligne de commande, sans bouton de réparation MSI dans Windows.

## Création du programme d’installation natif

Dans MSYS2 UCRT64, créez le paquet portable puis le programme d’installation.

```bash
python scripts/package_windows.py
python scripts/create_setup.py
```

Le générateur réutilise le ZIP portable existant. Recréez-le après toute modification de l’application. Ces options et cet assistant concernent uniquement le programme natif. Inno Setup utilise un script distinct.
