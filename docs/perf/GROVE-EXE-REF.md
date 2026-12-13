# GROVE-EXE-REF — coquille officielle de `gta-unif`

Référence mesurée en flux le 13/12 à 01:35 :

| fichier | md5 | taille |
|---|---|---|
| `gta-unif/Grove.exe` | `8014db23349261421a3bf6720441d8f1` | 295 424 o |
| `gta-unif/ps3base_uwp.dll` | `c36ba73beeb2ce327c031a3249c4a6ff` | 69 076 418 o |

## Portée stricte

Seul `gta-unif` (paquet `local.privategrove.unif`) peut recevoir une coquille
modifiée. Interdits : le paquet GTA 0.8.282 `local.privategrove.shell`
(intouchable) et `lego-unif`.

## Procédure (toute modification de `Grove.exe`)

1. Sauvegarder l'origine hors partage avant tout dépôt ; md5 de la sauvegarde
   prouvé égal à la référence ci-dessus.
2. Dépôt en flux, aucun serveur HTTP, aucun fichier >50 Mo dans `/tmp`.
3. Restauration prouvée dans la **même** session (`trap EXIT` inclus) ;
   md5 final relu en flux.
4. Si la restauration échoue : déposer le marqueur `GROVE-DIRTY.txt` à côté
   de `Grove.exe` et ne pas lancer de session.
5. Contrôle md5 de `Grove.exe` avant chaque session (GTA, LEGO, forge).

## Candidate concernée

`presentmode` est la seule candidate concernée :
`Grove-presentmode-0012.exe`, md5 `fa0ce0c4def14dcd971fc8a228b050e7`.

## Encart pour forge (à copier dans son préflight)

> **Préflight Grove.exe (nouveau, requis).** Avant toute session, vérifier en
> flux le md5 de `gta-unif/Grove.exe` : il doit valoir
> `8014db23349261421a3bf6720441d8f1` (295 424 o). Tout md5 différent ⇒ refus
> immédiat, aucun lancement. Si `GROVE-DIRTY.txt` est présent dans `gta-unif`,
> la coquille est sale : restaurer l'origine depuis la sauvegarde hors
> partage, prouver le md5, puis seulement relancer. Ne jamais toucher aux
> paquets `local.privategrove.shell` (GTA 0.8.282) ni à `lego-unif`.
