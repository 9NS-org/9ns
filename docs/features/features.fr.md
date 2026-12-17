# 9NS – Référence des fonctionnalités

[English](features.md) · [العربية](features.ar.md) · [Deutsch](features.de.md) · [Español](features.es.md) · [فارسی](features.fa.md) · **Français** · [हिन्दी](features.hi.md) · [Հայերեն](features.hy.md) · [日本語](features.ja.md) · [한국어](features.ko.md) · [Bahasa Melayu](features.ms.md) · [Русский](features.ru.md) · [Türkçe](features.tr.md) · [简体中文](features.zh_CN.md)

9NS est un client DNS système, un proxy et un moteur de routage pour Windows. Il écoute le trafic DNS système sur le port local 53 et achemine les requêtes via des amonts, des pools, des règles et des intégrations de sécurité facultatives. Cette page décrit les principales capacités de l’application ; voir [README.md](../../README.md) pour la présentation du projet et [install.md](../install/install.md) pour l’installation, la réparation et la désinstallation.

## Protocoles DNS et stamps de résolveur

9NS prend en charge ces protocoles d’amont :

- **DNS simple :** UDP et TCP classiques sur le port 53, avec repli et contrôle des délais d’attente.
- **DNS over HTTPS (DoH) :** DNS chiffré sur HTTP/2. Des IP d’amorçage configurables évitent de dépendre de l’amorçage DNS lorsqu’on joint un résolveur par nom d’hôte.
- **DNS over TLS (DoT) :** TLS sur le port TCP 853, avec l’indication de nom de serveur (SNI) et la vérification via le magasin de certificats racine de Windows.
- **DNSCrypt v2 :** DNS chiffré et authentifié avec DNSCrypt v2.
- **DNSCrypt anonymisé :** Routage DNSCrypt à deux sauts via des relais. Les stamps DNS utilisent l’identifiant de protocole `0x81`.
- **Oblivious DoH (ODoH) :** Requêtes chiffrées en HPKE envoyées via des relais ODoH, de sorte que la cible et le relais se partagent la connaissance du client et de la requête. Les stamps utilisent l’identifiant `0x85` ; le fonctionnement direct vers la cible est aussi pris en charge lorsqu’il est configuré.
- **DNS over QUIC (DoQ) :** Flux QUIC sur UDP port 853, avec TLS 1.3 et ALPN `doq`.

Les stamps DNS (`sdns://`) peuvent être importés et décodés pour les protocoles chiffrés pris en charge. Les informations de protocole du résolveur sont déduites du stamp.

## Amonts, pools et répartition de charge

Configurez des serveurs amont individuels, regroupez-les en pools et choisissez une cible par défaut. Stratégies de pool :

- **Basculement :** Essayer les serveurs par ordre de priorité et passer à un autre lorsqu’un serveur échoue.
- **Le plus rapide :** Préférer le serveur dont la latence aller-retour mesurée est la plus faible.
- **Tourniquet :** Répartir les requêtes uniformément entre les membres sains.
- **Aléatoire :** Choisir au hasard parmi les membres actifs du pool.

L’interface Serveurs et pools (Servers & Pools) prend en charge les tests d’amont intégrés et la gestion des pools.

Les tests manuels envoient une requête A pour `test_hostname` (`example.com` par défaut). Utilisez un nom public sans point final. Dans le navigateur de résolveurs publics, `concurrent_server_checks` limite le nombre de tests simultanés (10 par défaut, de 1 à 64) ; les autres sont mis en attente. Enregistrez les paramètres DNS avant le test. Ces réglages ne modifient pas les tests automatiques de la stratégie « Le plus rapide ».

## Règles, fichiers hosts et filtrage

Le moteur de règles évalue les règles dans l’ordre et applique la première règle correspondante. Les motifs prennent en charge les jokers comme `*.example.com`, `*` et `ad*.domain.org` ; dans l’éditeur de règles, séparez les noms d’hôte par des points-virgules ou des retours à la ligne.

L’assistant de premier lancement ajoute une règle par défaut modifiable. Au départ, elle correspond à `*` et utilise le serveur ou le groupe par défaut. L’interface ne permet ni de la déplacer ni de la supprimer ; les nouvelles règles sont insérées au-dessus.

Les règles peuvent être limitées par type de requête DNS (par exemple A, AAAA, PTR ou ANY). Le proxy de bouclage ne prend pas en charge les règles liées à une interface réseau. Actions :

- **Traiter :** Acheminer la requête vers un amont ou un pool choisi.
- **Bloquer :** Renvoyer NXDOMAIN, une IP nulle (`0.0.0.0` ou `::`), REFUSED, ou ignorer silencieusement la requête.
- **Contourner :** Résoudre directement via l’adaptateur réseau système plutôt que par le chemin proxy configuré.
- **Local :** Renvoyer une adresse IPv4 ou IPv6 statique configurée.

Les fichiers au format hosts et les listes de blocage peuvent être importés dans le flux de travail des règles.

## Validation DNSSEC

Pour les réponses amont sécurisées prises en charge, 9NS valide le bit Authenticated Data (AD) et vérifie la validité des RRSIG par rapport aux dates de début et d’expiration. Les résultats sont signalés comme **Sécurisé**, **Non sécurisé**, **Bogus** ou **Indéterminé**. Les réponses Bogus sont renvoyées en SERVFAIL afin de ne pas accepter de réponses échouant à la validation.

## Confidentialité, DNS des adaptateurs et récupération

9NS configure des adresses DNS de bouclage double pile (`127.0.0.1` et `::1`) sur les adaptateurs réseau actifs et atténue les fuites DNS multi-résidents de Windows en gérant la stratégie `DisableSmartNameResolution`.

Une surveillance de récupération après plantage isolée surveille le proxy principal et peut restaurer les paramètres DNS d’origine des adaptateurs après une fin inattendue. L’application fournit aussi une commande explicite de restauration DNS : `9ns.exe --restore-dns`.

## Interface et diagnostics

L’application propose ces vues principales via la barre latérale (`Ctrl+1`–`Ctrl+5`) :

- **Journal des requêtes (Query Log) :** Historique borné des requêtes avec recherche de domaine (`Ctrl+F`), filtrage par statut, tri numérique de la latence et actions par clic droit pour bloquer, contourner ou inspecter. L’affichage du journal et son filtre de statut par défaut se règlent dans **Paramètres → Général → Journal des requêtes**.
- **Serveurs et pools (Servers & Pools) :** Serveurs amont, pools, cible par défaut et tests de latence intégrés. Rechercher les membres du pool par nom ou protocole et sélectionner ou désélectionner tous les membres d’un coup. Sélection par cases à cocher avec en-tête de sélection globale à trois états, suppression et test groupés avec résultat par ligne, et options EDNS/HTTP/3 par serveur.
- **Règles (Rules) :** Règles de routage et de blocage par première correspondance, avec réorganisation au clavier.
- **Paramètres (Settings) :** Options d’écoute et de cache, sécurité, fonctionnement en arrière-plan, journalisation et paramètres facultatifs du proxy de transfert local.
- **Journal (Log) :** Rechercher avec Ctrl+F dans les 5 000 derniers messages de diagnostic, filtrer par niveau et copier les entrées correspondantes. Faire défiler vers le haut met en pause le défilement automatique ; **Dernier** le reprend. **Effacer le journal** ne vide que l’historique en mémoire.

La barre d’état affiche les totaux de requêtes en direct, les requêtes bloquées, les requêtes par seconde et le taux de succès du cache.

L’inspecteur de requêtes DNS sépare le résumé d’événement, la requête et la réponse. Il affiche les champs décodés – notamment les cibles CNAME, la préférence et l’échange MX, ainsi que la priorité, le poids, le port et la cible SRV – à côté des données hexadécimales brutes. Les sections de paquet manquantes ou mal formées sont identifiées explicitement. Les utilisateurs peuvent rechercher dans les champs décodés et filtrer les lignes hexadécimales, ASCII et de décalage du paquet ; le filtrage hexadécimal est temporisé et met en évidence la première correspondance de chaque ligne visible.

## Navigateur de résolveurs et relais publics

Le navigateur se synchronise avec le [dépôt officiel des résolveurs DNSCrypt](https://github.com/DNSCrypt/dnscrypt-resolvers), y compris les résolveurs publics, les relais, les serveurs ODoH et les relais ODoH. Il prend en charge la recherche par nom, pays et protocole, les filtres de capacités DNSSEC, sans journaux et sans filtrage, ainsi que la mesure RTT en direct. Cliquez sur une ligne ou sa case à cocher pour la sélectionner, ou utilisez Ctrl/Maj-clic pour sélectionner plusieurs lignes. La latence est triée numériquement par défaut et indiquée par des couleurs seuils.

Les utilisateurs peuvent importer des listes de résolveurs ou de relais depuis des fichiers Markdown (`.md` ou `.markdown`), CSV et TXT jusqu’à 8 MiB. Les imports remplacent le catalogue actuellement affiché ; **Actualiser depuis le Web** restaure la liste intégrée du dépôt. Les éléments dont le stamp est mal formé sont marqués **Invalide** dans le navigateur, et l’import d’un stamp invalide dans la configuration du résolveur est refusé. Les stamps de relais ne sont pas acceptés comme amonts de résolveur autonomes. Le navigateur prend aussi en charge l’import de serveur en un clic et la génération de pools de serveurs.

L’importateur accepte les extensions sans distinction de casse, avec ou sans point initial, et supprime une marque d’ordre des octets UTF-8 initiale. Les entrées Markdown utilisent des titres `##` et un stamp sur sa propre ligne. Le CSV reconnaît des noms d’en-tête normalisés (casse, espaces, soulignés et tirets ignorés), dont `stamp` et des alias comme `sdns` ou `resolverstamp` ; les lignes sans en-tête sont aussi acceptées lorsqu’un champ commence par `sdns://`. Les champs CSV entre guillemets peuvent contenir des virgules, des guillemets doublés et des retours à la ligne. Des champs de capacité et descriptions facultatifs peuvent fournir les indicateurs DNSSEC, sans journal et sans filtrage. Les fichiers TXT ignorent les lignes vides et celles commençant par `#` ou `//` ; un stamp peut apparaître seul ou après un nom d’entrée. Un fichier TXT contenant des titres Markdown `##` est analysé comme du Markdown.

Les échecs de lecture et d’analyse utilisent des valeurs `ListErrorCode` stables plutôt que d’obliger l’interface à faire correspondre des textes de diagnostic anglais. Les codes distinguent la limite de taille de 8 MiB, l’entrée vide, l’échec de lecture, une lecture sans progrès, un champ CSV entre guillemets non terminé, l’absence d’entrées et une extension non prise en charge. L’interface localise ces conditions connues et conserve les détails de lecture fournis par le système d’exploitation comme texte complémentaire. Les échecs d’ouverture de fichier de `QFile::open()` affichent toujours directement le `errorString()` de Qt ; ils ne sont pas encore classés via cette énumération.

## Service d’arrière-plan Windows

9NS peut fonctionner comme service d’arrière-plan Windows lorsqu’aucun utilisateur n’est connecté. Commandes de service :

```cmd
9ns.exe --install-service
9ns.exe --uninstall-service
9ns.exe --start-service
9ns.exe --stop-service
9ns.exe --enable-service-autostart
9ns.exe --disable-service-autostart
9ns.exe --service
```

La désactivation du démarrage automatique fait passer le service en Manuel ; elle n’arrête pas un service déjà en cours d’exécution et n’empêche pas un démarrage explicite ultérieur. Les commandes de démarrage et d’arrêt attendent que le gestionnaire de contrôle des services confirme l’état demandé. Pour les choix de composants d’installation et le comportement de mise à niveau du service, voir [install.md](../install/install.md).

## Pilote de garde DNS noyau facultatif

Le pilote de callout NineNsFlt de la plateforme de filtrage Windows bloque le trafic DNS (UDP/TCP port 53) vers les adresses non locales et impose la résolution DNS via 9NS au niveau du noyau. Il est inclus dans le paquet portable et l’installateur natif, mais reste facultatif. Il s’installe comme service noyau dépendant du moteur de filtrage de base (BFE).

Le pilote est signé en test par défaut. Utilisez-le uniquement sur une machine de test avec le mode signature de test activé et faites confiance au certificat utilisé pour signer le paquet, ou utilisez un certificat de signature de code approuvé. Tant que la garde est active, elle bloque aussi le trafic amont DNS en clair de 9NS lui-même ; utilisez plutôt un amont chiffré comme DoH, DoT, DoQ, ODoH ou DNSCrypt.

## Proxy de transfert local

Le proxy de transfert local facultatif accepte **SOCKS5**, **SOCKS4/4a** et **HTTP CONNECT** sur un port TCP à détection automatique. Il n’écoute que sur le bouclage (`127.0.0.1` et, si disponible, `::1`), est désactivé par défaut et fonctionne en mode interface graphique et service. Le port par défaut est `1080` ; les paramètres prennent effet au prochain démarrage du moteur. Un port proxy occupé est journalisé sans arrêter le DNS.

Utilisez la résolution de nom d’hôte distante SOCKS5 (souvent appelée `socks5h`) ou SOCKS4a pour faire passer les noms d’hôte par 9NS plutôt que par le client. Ces résolutions suivent les règles DNS normales, le cache, les pools et le pipeline DNSSEC, et apparaissent dans le journal des requêtes. Les règles de blocage refusent les connexions ; les règles locales utilisent l’adresse statique configurée. Une règle de contournement ne contourne pas la résolution DNS pour les cibles de transfert, et les adresses numériques ne peuvent pas récupérer un nom d’hôte déjà résolu par le client.

L’authentification facultative par nom d’utilisateur/mot de passe prend en charge SOCKS5 et HTTP Basic ; les deux identifiants doivent être configurés ensemble. SOCKS4/4a est refusé lorsque l’authentification est activée. Les identifiants sont stockés dans le fichier de configuration protégé mais ne sont pas chiffrés séparément. Le proxy ne prend en charge que TCP CONNECT – pas SOCKS BIND, UDP ASSOCIATE ni le transfert HTTP ordinaire. Les connexions sont plafonnées à 128 avec un délai d’inactivité de relais de 120 secondes.

## Proxy d’amont DNS sortant

Le bloc de configuration séparé `upstream_proxy` achemine les **transports d’amont DNS** pris en charge via un proxy HTTP CONNECT ou SOCKS5. Il n’achemine pas via le proxy sortant les connexions applicatives acceptées par le proxy de transfert local.

Le port `0` sélectionne `1080` pour SOCKS5 ou `8080` pour HTTP. DoH et ODoH utilisent WinHTTP et nécessitent un proxy HTTP, pas SOCKS5 ; l’épinglage des IP d’amorçage est ignoré car le proxy atteint la destination. Le DNS simple utilise TCP lorsqu’il est proxifié, et DoT utilise un tunnel. Les combinaisons non prises en charge sont refusées plutôt que de basculer silencieusement en DNS direct, et un échec de requête DNS ne déclenche pas de repli en connexion directe. Le nom d’hôte du proxy lui-même peut être résolu par le système hors du tunnel. Les amonts DoQ et DNSCrypt ne sont pas pris en charge avec un proxy d’amont.

## Configuration

La configuration est stockée dans `%ProgramData%\9NS\config.json`. Les blocs facultatifs `forward_proxy` et `upstream_proxy` sont désactivés par défaut ; les omettre préserve le comportement DNS seul. Voir [`src/config/config.example.json`](../../src/config/config.example.json) pour un exemple complet.
