<div align="center">

<img src="../../src/resources/9ns-mark.svg" alt="9NS" width="128" height="128">

# 9NS

**Client DNS avancé pour Windows**

[English](../../README.md) · [العربية](README.ar.md) · [Deutsch](README.de.md) · [Español](README.es.md) · [فارسی](README.fa.md) · **Français** · [हिन्दी](README.hi.md) · [Հայերեն](README.hy.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [Bahasa Melayu](README.ms.md) · [Русский](README.ru.md) · [Türkçe](README.tr.md) · [简体中文](README.zh_CN.md)

</div>

## Présentation

**9NS** sert de client, de proxy et de moteur de routage DNS sous Windows 10 et 11 (x64). Il reçoit les requêtes du système sur le port local 53 et les transmet aux serveurs ou groupes choisis selon vos règles de filtrage et vos paramètres de chiffrement.

Consultez [install.md](../install/install.fr.md) pour installer, mettre à jour, automatiser l’installation, réparer ou désinstaller 9NS.

## Fonctionnalités

- Utilisez le DNS chiffré avec DoH, DoT, DoQ, DNSCrypt ou ODoH, ou le DNS en clair.
- Sélectionnez les serveurs et les groupes par basculement, par temps de réponse, à tour de rôle ou au hasard.
- Acheminez ou bloquez les requêtes selon le motif du domaine et le type de requête. Importez des fichiers hosts et des listes de blocage.
- Vérifiez les réponses avec DNSSEC et distinguez les résultats sécurisés, non sécurisés, invalides et indéterminés.
- Utilisez le bouclage IPv4 et IPv6 et réduisez les fuites DNS sur les machines à plusieurs interfaces. Un processus de surveillance peut restaurer les paramètres DNS des cartes réseau après un arrêt imprévu.
- Recherchez et filtrez les requêtes en temps réel, consultez les paquets bruts et décodés et mesurez la latence.
- Recherchez, triez et filtrez les résolveurs et relais publics puis comparez leur latence. Une liste importée remplace le catalogue affiché jusqu’à la prochaine actualisation en ligne.
- Vous pouvez exécuter un service Windows en arrière-plan, activer le pilote de protection DNS du noyau ou utiliser un proxy SOCKS/HTTP CONNECT accessible uniquement sur l’interface de bouclage.

[features.md](../features/features.md) détaille les protocoles, les outils de l’interface, les imports et les limites du proxy.

## Prérequis

- Windows 10 ou 11 (x64).
- Droits d’administration pour gérer le DNS local et les cartes réseau.
- Le pilote facultatif nécessite le Windows Driver Kit et un certificat de signature approuvé ou une configuration de signature de test.

## Compilation

À la racine du projet, exécutez ces commandes dans un terminal MSYS2 UCRT64 avec CMake, Ninja, Qt 6.12.1, GCC 16.2.x, C++26, OpenSSL, libsodium, nlohmann-json.

```bash
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR="$(cygpath -m "$MSYSTEM_PREFIX")"
cmake --build build-win
```

Sous Linux, [scripts/setup-mxe-cross.sh](../../scripts/setup-mxe-cross.sh) construit les dépendances Qt avec MXE, compile l’application et les tests pour Windows et lance CTest sous Wine. Consultez [CONTRIBUTING.md](../../CONTRIBUTING.md) pour la compilation, les tests et la création des paquets.

## Configuration

La configuration se trouve dans `%ProgramData%\9NS\config.json`. Pour un exemple complet avec les paramètres facultatifs du proxy, consultez [src/config/config.example.json](../../src/config/config.example.json).

Au premier lancement, l’assistant enregistre la configuration avant de demander s’il faut démarrer le moteur DNS. Il ajoute une règle par défaut modifiable qui reste en fin de liste. Les paramètres DNS permettent de choisir le nom d’hôte des tests manuels et le nombre de serveurs testés simultanément.

Le navigateur se synchronise avec le dépôt officiel des résolveurs et relais publics de [DNSCrypt](https://github.com/DNSCrypt/dnscrypt-resolvers). Il accepte les fichiers Markdown (`.md` ou `.markdown`), CSV et TXT de 8 Mio maximum. Chaque entrée doit contenir une empreinte `sdns://` valide.

## Installation et désinstallation

L’assistant et l’outil en ligne de commande permettent d’installer, mettre à jour, réparer et désinstaller 9NS. [install.md](../install/install.fr.md) précise les prérequis, les options, la conservation des données et les procédures de récupération.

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
