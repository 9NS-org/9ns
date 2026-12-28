<div align="center">

<img src="../../src/resources/9ns-mark.svg" alt="9NS" width="128" height="128">

# 9NS

**Client DNS système avancé pour Windows et Linux**

[English](../../README.md) · [العربية](README.ar.md) · [Deutsch](README.de.md) · [Español](README.es.md) · [فارسی](README.fa.md) · **Français** · [हिन्दी](README.hi.md) · [Հայերեն](README.hy.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [Bahasa Melayu](README.ms.md) · [Русский](README.ru.md) · [Türkçe](README.tr.md) · [简体中文](README.zh_CN.md)

</div>

<div align="center">
  <img src="../Main.png" alt="Fenêtre principale de 9NS avec la barre latérale Logs, DNS et Settings et le tableau des serveurs DNS" width="900">
</div>

## Présentation

**9NS** est un client, un proxy et un moteur de routage DNS pour Windows 10 et 11 (x64) ainsi que pour Linux (x86_64). Il reçoit les requêtes DNS du système sur le port local 53 et les transmet via des amonts configurables, des transports chiffrés, des pools de serveurs et des règles de filtrage.

Consultez [install.md](../install/install.fr.md) pour installer, mettre à jour, automatiser l’installation, réparer ou désinstaller 9NS.

## Fonctionnalités

- **DNS chiffré :** DNS over HTTPS (DoH), DoH over HTTP/3 (le type DoH3 est enregistré mais pas encore implémenté), DNS over TLS (DoT), DNS over QUIC (DoQ), DNSCrypt et Oblivious DoH (ODoH) ; le DNS en clair est également disponible.
- **Sélection du résolveur :** configurez des serveurs amont et des pools avec basculement, serveur le plus rapide, tourniquet ou tirage au hasard. Les options EDNS par amont couvrent la taille de charge, les préfixes de sous-réseau client, NSID, les cookies et les options personnalisées.
- **Règles et filtrage :** acheminez ou bloquez les domaines selon le motif et le type de requête. Importez des fichiers hosts et des listes de blocage.
- **DNSSEC :** vérifiez les réponses amont sécurisées et distinguez les résultats sécurisés, non sécurisés, invalides et indéterminés.
- **Confidentialité :** bouclage double pile, atténuation des fuites DNS sur les machines à plusieurs interfaces et un processus de surveillance qui peut restaurer les paramètres DNS des cartes réseau après un arrêt imprévu. Les contrôles de stratégie DNS facultatifs interceptent le DNS injecté, bloquent le DNS TCP système et contournent le DNS local pendant la connexion aux portails captifs.
- **Outils de requête :** parcourez l’historique des requêtes en direct, examinez les détails des paquets décodés et bruts, recherchez et filtrez les résultats et mesurez la latence.
- **Navigateur de résolveurs :** recherchez des résolveurs et relais publics, mesurez la latence, triez et filtrez les entrées et importez des listes Markdown, CSV ou TXT. Une liste importée remplace le catalogue affiché jusqu’à la prochaine actualisation en ligne.
- **Intégrations facultatives :** exécutez un service Windows en arrière-plan ou un résolveur systemd Linux, activez le pilote de protection DNS du noyau ou utilisez un proxy de transfert SOCKS/HTTP CONNECT accessible uniquement sur l’interface de bouclage.
- **[Personal DNS Servers](../dnsserver/SERVER.md):** Déployez et gérez un résolveur Linux via SSH.
- **DNS Checker:** Lorsque le moteur 9NS fonctionne, saisissez une URL ou un nom d’hôte.

[features.md](../features/features.fr.md) détaille les protocoles, les outils de l’interface, les imports et les limites du proxy.

## Prérequis

### Windows

- Windows 10 ou 11, 64 bits x64.
- Droits d’administration pour exécuter l’application, car elle gère le DNS local et les paramètres des cartes réseau.
- Le pilote facultatif nécessite le Windows Driver Kit et un certificat de signature approuvé ou une configuration de signature de test.

### Linux

- Une distribution x86_64 avec systemd (Debian, Ubuntu, Fedora et RHEL sont les cibles qualifiées).
- Qt 6.12.1, OpenSSL 3 avec QUIC et HPKE, libsodium, libcurl et libsystemd.
- Droits d’administration pour exécuter le `9ns.service` fourni sur le port 53. L’application de bureau s’exécute en tant qu’utilisateur normal et propose un aperçu sur le port 1053.

## Compilation

À la racine du projet, exécutez ces commandes dans un terminal MSYS2 UCRT64 avec CMake, Ninja, Qt 6.12.1, GCC 16.2.x, C++26, OpenSSL, libsodium, libssh et nlohmann-json.

```bash
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR="$(cygpath -m "$MSYSTEM_PREFIX")"
cmake --build build-win
```

Sous Linux, compilez nativement avec CMake, Ninja et la même chaîne d’outils figée :

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

Créez `9ns_1.5.7_amd64.deb` ou `9ns-1.5.7.x86_64.rpm` avec `-DNS9_FORMAT=DEB` ou `-DNS9_FORMAT=RPM` et `cpack`. Consultez [CONTRIBUTING.md](../../CONTRIBUTING.md) pour la chaîne d’outils complète et les règles d’empaquetage.

Sous Linux, [`scripts/setup-mxe-cross.sh`](../../scripts/setup-mxe-cross.sh) n’est plus nécessaire pour une compilation native ; le script reste utile pour la compilation croisée du binaire Windows depuis Linux. Consultez [CONTRIBUTING.md](../../CONTRIBUTING.md) pour la compilation, les tests et la création des paquets.

## Configuration

Sous Windows, la configuration de l’application est stockée dans `%ProgramData%\9NS\config.json`. Sous Linux, le profil du service se trouve dans `/etc/9ns/config.json` et l’aperçu de bureau dans `~/.config/9ns/config.json`. Les paramètres de proxy facultatifs et un exemple complet figurent dans [`src/config/config.example.json`](../../src/config/config.example.json).

### Premier lancement et paramètres DNS

Terminez l’assistant de premier lancement pour enregistrer `"First start wizard": true` dans `config.json`. Une annulation laisse le fichier intact et l’assistant réapparaît au lancement suivant. Si une configuration sans cette marque existe déjà, 9NS demande confirmation avant de la remplacer. Enregistrer et démarrer le moteur sont deux choix distincts. L’assistant ajoute une règle **Par défaut** modifiable qui correspond d’abord à `*` et utilise le serveur ou le pool par défaut. Elle reste en dernière position et ne peut pas être supprimée dans l’interface des règles ; les nouvelles règles sont insérées au-dessus.

Dans **Paramètres → DNS → Validation et diagnostics**, le **Nom d’hôte de test** (`test_hostname`) vaut `example.com` par défaut. Les serveurs testés reçoivent ce nom : choisissez un nom d’hôte public. Les **Vérifications simultanées de serveurs** (`concurrent_server_checks`) valent 10 par défaut (plage 1–64). Dans le navigateur de résolveurs publics, les vérifications au-delà de cette limite attendent un emplacement libre. Enregistrez avant de lancer de nouveaux tests manuels ; ces réglages ne contrôlent pas les vérifications automatiques du pool le plus rapide.

Le groupe **Protection DNS** contient quatre paramètres facultatifs (tous par défaut à `false`) :

- `clear_dns_cache_on_change` vide le cache de réponses du résolveur de bureau en cours d’exécution et tente de vider le cache du client DNS Windows après l’enregistrement, l’import ou le rechargement d’une configuration modifiée. Les brouillons, les écritures échouées et les enregistrements sans changement ne vident aucun des deux caches. Le service Windows dispose de son propre cache et lit les paramètres enregistrés au redémarrage.
- `intercept_injected_dns` force le port UDP 53 via 9NS pour que les filtres tiers ne puissent pas injecter de DNS vers des résolveurs distants. Appliqué par le garde DNS du noyau facultatif NineNsFlt.
- `block_system_dns_tcp` bloque le DNS en clair par TCP depuis le résolveur système vers les destinations hors bouclage. Le bouclage reste autorisé. Également appliqué par le pilote NineNsFlt.
- `captive_portal_and_local_bypass` détecte les portails captifs et achemine les noms locaux (et le trafic de connexion au portail) vers le DNS de la carte réseau pendant cinq minutes maximum par session de portail.

**Paramètres → Général → Journal des requêtes** contient les préférences d’affichage par utilisateur (afficher ou masquer le journal des requêtes et un filtre de statut par défaut). Elles sont stockées dans les paramètres utilisateur, pas dans `config.json`.

Le navigateur de résolveurs se synchronise avec le [dépôt officiel des résolveurs et relais publics DNSCrypt](https://github.com/DNSCrypt/dnscrypt-resolvers). Les imports utilisateur acceptent les fichiers Markdown (`.md`/`.markdown`), CSV et TXT jusqu’à 8 Mio ; chaque entrée doit contenir une empreinte `sdns://` valide.

## Installation et désinstallation

Sous Windows, l’assistant natif (`9NS-Setup-1.5.7.exe`) et le paquet MSI (`9NS-Setup-1.5.7.msi`) prennent en charge l’installation, la mise à jour, la réparation et la désinstallation. Un ZIP portable (`9ns-windows-x64.zip`) est également publié.

Sous Linux, installez le paquet de distribution avec `sudo apt install ./9ns_1.5.7_amd64.deb` ou `sudo dnf install ./9ns-1.5.7.x86_64.rpm`. Le paquet fournit l’application de bureau (`/usr/bin/9ns`), le résolveur sans interface (`/usr/libexec/9ns/9nsd`) et deux unités systemd. Rien n’est activé ni démarré à l’installation : créez `/etc/9ns/config.json` à partir de l’exemple dans `/usr/share/9ns/config.json`, puis lancez `sudo systemctl enable --now 9ns.service`. Le service distinct `9ns-dns.service` est facultatif et oriente le DNS de l’hôte vers le résolveur.

Pour les prérequis, les options en ligne de commande, la conservation des données et les procédures de récupération, consultez [install.md](../install/install.fr.md).

## Faire un don

9NS est un logiciel libre et gratuit. Un don en bitcoins contribue à sa maintenance.

**BTC (Native SegWit / bech32)**

```
bc1qe0fg8qsc6n7ffke22qz38727e0nxnersq0en2u
```

Cette adresse figure aussi dans **À propos de 9NS** et via le bouton **Faire un don** du navigateur de résolveurs publics.

---

## Licence

9NS est distribué sous licence GNU Affero General Public License v3.0. Consultez [LICENSE](../../LICENSE) pour en savoir plus.
