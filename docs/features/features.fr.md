# 9NS – Référence des fonctionnalités

[English](features.md) · [العربية](features.ar.md) · [Deutsch](features.de.md) · [Español](features.es.md) · [فارسی](features.fa.md) · **Français** · [हिन्दी](features.hi.md) · [Հայերեն](features.hy.md) · [日本語](features.ja.md) · [한국어](features.ko.md) · [Bahasa Melayu](features.ms.md) · [Русский](features.ru.md) · [Türkçe](features.tr.md) · [简体中文](features.zh_CN.md)

9NS est un client DNS système, un proxy et un moteur de routage pour Windows et Linux. Il écoute le trafic DNS système sur le port local 53 et achemine les requêtes via des amonts, des pools, des règles et des intégrations de sécurité facultatives. Cette page décrit les principales capacités de l’application ; voir [README.md](../../README.md) pour la présentation du projet et [install.md](../install/install.fr.md) pour l’installation, la réparation et la désinstallation.

## Protocoles DNS et stamps de résolveur

9NS prend en charge ces protocoles d’amont :

- **DNS simple :** UDP et TCP classiques sur le port 53, avec repli et contrôle des délais d’attente.
- **DNS over HTTPS (DoH) :** DNS chiffré sur HTTP/2. Des IP d’amorçage configurables évitent de dépendre de l’amorçage DNS lorsqu’on joint un résolveur par nom d’hôte.
- **DNS over HTTPS 3 (DoH3) :** DoH sur HTTP/3. Le type `doh3` est validé et enregistré, mais signale « not implemented in this build » jusqu’à la livraison d’un client HTTP/3 ; utilisez `doh` ou `doq` en attendant.
- **DNS over TLS (DoT) :** TLS sur le port TCP 853, avec l’indication de nom de serveur (SNI) et la vérification via le magasin de confiance de la plateforme.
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

Les onglets **Serveurs DNS** et **Pools** prennent en charge les tests d’amont intégrés et la gestion des pools. Les deux tableaux partagent une colonne de cases à cocher avec un en-tête de sélection globale à trois états, un tri typé et des colonnes redimensionables dont les largeurs et l’ordre sont conservés. La sélection est liée à des identifiants métier stables et survit donc au tri et aux reconstructions. La **Suppression** groupée (avec confirmation, liste d’omission consciente des dépendances et rapport de résultat) est disponible dans les deux tableaux. Le **Test** groupé est disponible dans le tableau des serveurs DNS (progression par ligne, sélection conservée et résumé nommant chaque échec). Les tests manuels ici, dans l’éditeur de serveurs et dans le navigateur de résolveurs publics envoient une requête A pour le **Nom d’hôte de test**. Réglez-le dans **Paramètres → DNS → Validation et diagnostics** (`test_hostname` ; `example.com` par défaut). Utilisez un nom DNS public sans point final. Les **Vérifications simultanées de serveurs** (`concurrent_server_checks`) limitent le nombre de vérifications du navigateur exécutées en parallèle : 10 par défaut, configurable de 1 à 64. Les vérifications supplémentaires sont mises en file d’attente plutôt qu’ignorées. Enregistrez les paramètres avant le test. Les vérifications automatiques du pool **Le plus rapide** utilisent toujours `example.com` et ignorent la limite de concurrence manuelle.

### Options EDNS par amont

Chaque serveur DNS peut porter ses propres paramètres EDNS (clé JSON `edns`) :

- **Activer les options EDNS** (`enabled`) — active le bloc pour cet amont.
- **Taille de charge UDP** (`payload_size`) — 512–4096, par défaut 1232.
- **Sous-réseau client (ECS)** (`client_subnet`) — avec longueur de préfixe IPv4 0–32 (par défaut 24) et IPv6 0–128 (par défaut 56).
- **NSID** (`nsid`) — demande l’option d’identité du serveur.
- **Cookies** (`cookies`) — active les cookies DNS.
- **Options personnalisées** (`options`) — une liste d’entrées `{ "code": 1–65535, "hex": "..." }`.

La validation rejette les tailles de charge hors de 512–4096, les longueurs de préfixe hors de leurs plages, les codes d’option hors de 1–65535, les codes en double et les codes personnalisés qui entrent en collision avec les bascules dédiées NSID (3), ECS (8) ou cookie (10). La taille de charge EDNS et les options participent à la clé du cache de réponses.

## Règles, fichiers hosts et filtrage

Le moteur de règles évalue les règles dans l’ordre et applique la première règle correspondante. Les motifs prennent en charge les jokers comme `*.example.com`, `*` et `ad*.domain.org` ; dans l’éditeur de règles, séparez les noms d’hôte par des points-virgules ou des retours à la ligne.

Les règles peuvent être limitées par type de requête DNS (par exemple A, AAAA, PTR ou ANY). Le proxy de bouclage ne prend pas en charge les règles liées à une interface réseau. Actions :

- **Traiter :** Acheminer la requête vers un amont ou un pool choisi.
- **Bloquer :** Renvoyer NXDOMAIN, une IP nulle (`0.0.0.0` ou `::`), REFUSED, ou ignorer silencieusement la requête.
- **Contourner :** Résoudre directement via l’adaptateur réseau système plutôt que par le chemin proxy configuré.
- **Local :** Renvoyer une adresse IPv4 ou IPv6 statique configurée.

Les fichiers au format hosts et les listes de blocage peuvent être importés dans le flux de travail des règles.

La fin de l’assistant de premier lancement crée une règle **Par défaut** en bas de liste. Elle correspond d’abord à `*` et utilise le serveur ou le pool par défaut global. Vous pouvez modifier la règle et choisir une cible explicite, mais ni la supprimer ni la déplacer dans l’interface des règles. Les nouvelles règles, y compris celles créées depuis le journal des requêtes, sont insérées au-dessus. En JSON, l’assistant enregistre `"First start wizard": true` et marque la dernière règle avec `"is_default_rule": true`. Si une configuration terminée ne contient pas de règle marquée, 9NS en ajoute une lors du chargement du fichier.

## Validation DNSSEC

Pour les réponses amont sécurisées prises en charge, 9NS valide le bit Authenticated Data (AD) et vérifie la validité des RRSIG par rapport aux dates de début et d’expiration. Les résultats sont signalés comme **Sécurisé**, **Non sécurisé**, **Bogus** ou **Indéterminé**. Les réponses Bogus sont renvoyées en SERVFAIL afin de ne pas accepter de réponses échouant à la validation.

## Confidentialité, DNS des adaptateurs et récupération

9NS configure des adresses DNS de bouclage double pile (`127.0.0.1` et `::1`) sur les adaptateurs réseau actifs et atténue les fuites DNS multi-résidents de Windows en gérant la stratégie `DisableSmartNameResolution`.

Une surveillance de récupération après plantage isolée surveille le proxy principal et peut restaurer les paramètres DNS d’origine des adaptateurs après une fin inattendue. L’application fournit aussi une commande explicite de restauration DNS : `9ns.exe --restore-dns`.

## Options de stratégie DNS

**Paramètres → DNS → Protection DNS** contient quatre paramètres facultatifs (tous par défaut à `false`). Le premier est un comportement de cache ; les trois autres sont des options de stratégie réservées à Windows :

- **Vider le cache DNS lors de l’enregistrement de la configuration** (`clear_dns_cache_on_change`) — vide le cache de réponses du résolveur de bureau en cours d’exécution et tente de vider le cache du client DNS Windows après l’enregistrement, l’import ou le rechargement d’une configuration modifiée.
- **Intercepter les paquets DNS injectés par des filtres tiers** (`intercept_injected_dns`) — force le port UDP 53 via 9NS pour que les filtres ne puissent pas injecter de DNS vers des résolveurs distants. Appliqué par le pilote de garde DNS noyau facultatif NineNsFlt.
- **Bloquer le DNS en clair par TCP depuis le résolveur système** (`block_system_dns_tcp`) — bloque le port TCP 53 vers les destinations hors bouclage (le bouclage est exclu pour que 9NS continue de fonctionner). Également appliqué par le pilote NineNsFlt.
- **Détecter les portails captifs et contourner le DNS local** (`captive_portal_and_local_bypass`) — les noms locaux et, pendant la connexion au portail, les autres requêtes DNS sont envoyés au serveur DNS de l’adaptateur actif (non chiffré) pendant cinq minutes maximum par session de portail, sans toucher aux amonts configurés ni au cache de réponses.

## Interface et diagnostics

La navigation principale est une barre latérale repliable avec trois destinations : **Journaux**, **DNS** et **Paramètres**. Le basculement alterne entre icône+titre et icônes seules et est mémorisé entre les sessions. Chaque destination regroupe le travail associé derrière des onglets de formulaire. Les raccourcis clavier vont directement à un onglet (`Ctrl+1`–`Ctrl+6`) :

| Raccourci | Destination | Onglet |
| --- | --- | --- |
| `Ctrl+1` | Journaux | Journal des requêtes |
| `Ctrl+2` | DNS | Serveurs DNS |
| `Ctrl+3` | DNS | Pools |
| `Ctrl+4` | DNS | Règles |
| `Ctrl+5` | Paramètres | (onglet Paramètres actuel) |
| `Ctrl+6` | Journaux | Journal système |

- **[Personal DNS Servers](../dnsserver/SERVER.md):** Déployez et gérez un résolveur Linux via SSH.
- **DNS Checker:** Lorsque le moteur 9NS fonctionne, saisissez une URL ou un nom d’hôte. Exportez les réponses au format CSV. Les requêtes PTR utilisent les adresses renvoyées par les requêtes A et AAAA.
- **Journaux → Journal des requêtes :** Historique borné des requêtes avec recherche de domaine (`Ctrl+F`), filtrage par statut, tri numérique de la latence et actions par clic droit pour bloquer, contourner ou inspecter. L’affichage du journal et son filtre de statut par défaut se règlent dans **Paramètres → Général → Journal des requêtes**.
- **Journaux → Journal système :** Rechercher avec Ctrl+F dans les 5 000 derniers messages de diagnostic, filtrer par niveau et copier les entrées correspondantes. Faire défiler vers le haut met en pause le défilement automatique ; **Dernier** le reprend. **Effacer le journal** ne vide que l’historique en mémoire.
- **DNS → Serveurs DNS :** Résolveurs amont, cible par défaut et tests de latence intégrés. Sélection par cases à cocher avec en-tête de sélection globale à trois états, suppression groupée (les deux tableaux) et test groupé (serveurs) avec résultat par ligne, et options EDNS et DoH3 par serveur. **Résolveurs publics** ouvre le navigateur pour la recherche, la mesure et l’import.
- **DNS → Pools :** Groupes de serveurs DNS avec stratégies de basculement, le plus rapide, tourniquet ou aléatoire. Rechercher les membres du pool par nom ou protocole et sélectionner ou désélectionner tous les membres d’un coup.
- **DNS → Règles :** Règles de routage et de blocage par première correspondance, avec réorganisation au clavier.
- **Paramètres :** Quatre onglets — *Général* (langue, fonctionnement en arrière-plan, journalisation, affichage du journal des requêtes), *DNS* (regroupé en *Écoute et cache*, *Intégration système*, *Protection DNS* et *Validation et diagnostics*), *Proxies* (transfert local entrant et proxy DNS sortant) et *Service Windows*.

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

La désactivation du démarrage automatique fait passer le service en Manuel ; elle n’arrête pas un service déjà en cours d’exécution et n’empêche pas un démarrage explicite ultérieur. Les commandes de démarrage et d’arrêt attendent que le gestionnaire de contrôle des services confirme l’état demandé. Pour les choix de composants d’installation et le comportement de mise à niveau du service, voir [install.md](../install/install.fr.md).

## Démon résolveur Linux et unités systemd

Sous Linux, le paquet inclut un résolveur sans interface (`9nsd`) et deux unités systemd. L’installation du paquet n’active ni ne démarre rien.

- **`9ns.service`** exécute `9nsd` en tant qu’utilisateur dynamique non privilégié avec `CAP_NET_BIND_SERVICE` et lit `/etc/9ns/config.json` via un identifiant systemd. Validez un profil avec `9nsd --check /etc/9ns/config.json`.
- **`9ns-dns.service`** est facultatif et oriente le DNS de l’hôte vers le résolveur en écrivant `/etc/9ns/dns-override.conf`. Il refuse de toucher tout fichier qu’il n’a pas créé ; arrêtez-le pour restaurer le comportement précédent du résolveur.

L’application de bureau écrit sa propre configuration d’aperçu dans `~/.config/9ns/config.json` et écoute sur le port 1053, sans jamais entrer en conflit avec le service. Seul `system_dns: true` dans le profil du service demande le routage système.

## Pilote de garde DNS noyau facultatif

Le pilote de callout NineNsFlt de la plateforme de filtrage Windows bloque le trafic DNS (UDP/TCP port 53) vers les adresses non locales et impose la résolution DNS via 9NS au niveau du noyau. Il est inclus dans le paquet portable et l’installateur natif, mais reste facultatif. Il s’installe comme service noyau dépendant du moteur de filtrage de base (BFE).

Le pilote est signé en test par défaut. Utilisez-le uniquement sur une machine de test avec le mode signature de test activé et faites confiance au certificat utilisé pour signer le paquet, ou utilisez un certificat de signature de code approuvé. Tant que la garde est active, elle bloque aussi le trafic amont DNS en clair de 9NS lui-même ; utilisez plutôt un amont chiffré comme DoH, DoT, DoQ, ODoH ou DNSCrypt.

## Proxy de transfert local

Le proxy de transfert local facultatif accepte **SOCKS5**, **SOCKS4/4a** et **HTTP CONNECT** sur un port TCP à détection automatique. Il n’écoute que sur le bouclage (`127.0.0.1` et, si disponible, `::1`), est désactivé par défaut et fonctionne en mode interface graphique et service. Le port par défaut est `1080` ; les paramètres prennent effet au prochain démarrage du moteur. Un port proxy occupé est journalisé sans arrêter le DNS.

Utilisez la résolution de nom d’hôte distante SOCKS5 (souvent appelée `socks5h`) ou SOCKS4a pour faire passer les noms d’hôte par 9NS plutôt que par le client. Ces résolutions suivent les règles DNS normales, le cache, les pools et le pipeline DNSSEC, et apparaissent dans le journal des requêtes. Les règles de blocage refusent les connexions ; les règles locales utilisent l’adresse statique configurée. Une règle de contournement ne contourne pas la résolution DNS pour les cibles de transfert, et les adresses numériques ne peuvent pas récupérer un nom d’hôte déjà résolu par le client.

L’authentification facultative par nom d’utilisateur/mot de passe prend en charge SOCKS5 et HTTP Basic ; les deux identifiants doivent être configurés ensemble. SOCKS4/4a est refusé lorsque l’authentification est activée. Les identifiants sont stockés dans le fichier de configuration protégé mais ne sont pas chiffrés séparément. Le proxy prend en charge les tunnels TCP CONNECT et, lorsque l’option **Transférer aussi les requêtes HTTP en clair** est activée (par défaut, `allow_plain_http`), le transfert HTTP en clair sous forme absolue. Il ne prend pas en charge SOCKS BIND ni UDP ASSOCIATE. Les connexions sont plafonnées à 128 avec un délai d’inactivité de relais de 120 secondes.

## Proxy d’amont DNS sortant

Le bloc de configuration séparé `upstream_proxy` achemine les **transports d’amont DNS** pris en charge via un proxy HTTP CONNECT ou SOCKS5. Il n’achemine pas via le proxy sortant les connexions applicatives acceptées par le proxy de transfert local.

Le port `0` sélectionne `1080` pour SOCKS5 ou `8080` pour HTTP. DoH et ODoH utilisent WinHTTP et nécessitent un proxy HTTP, pas SOCKS5 ; l’épinglage des IP d’amorçage est ignoré car le proxy atteint la destination. Le DNS simple utilise TCP lorsqu’il est proxifié, et DoT utilise un tunnel. Les combinaisons non prises en charge sont refusées plutôt que de basculer silencieusement en DNS direct, et un échec de requête DNS ne déclenche pas de repli en connexion directe. Le nom d’hôte du proxy lui-même peut être résolu par le système hors du tunnel. Les amonts DoQ et DNSCrypt ne sont pas pris en charge avec un proxy d’amont.

## Configuration

Sous Windows, la configuration est stockée dans `%ProgramData%\9NS\config.json`. Sous Linux, le profil du service se trouve dans `/etc/9ns/config.json` et l’aperçu de bureau dans `~/.config/9ns/config.json`. Les blocs facultatifs `forward_proxy` et `upstream_proxy` sont désactivés par défaut ; les omettre préserve le comportement DNS seul. Voir [`src/config/config.example.json`](../../src/config/config.example.json) pour un exemple complet.
