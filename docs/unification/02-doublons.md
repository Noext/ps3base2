# Corrections dupliquées, et spécifiques cachées

Relevé détaillé : `docs/unification/analyses/duplicates.md` (commit par commit,
fichier et ligne). Ce document est la synthèse décisionnelle.

## 1. Le même bug corrigé deux fois, différemment

### 1.1 La garde `note_hit` de `codewatch` — même diagnostic, deux noms

| branche | commit | date |
|---|---|---|
| `gta-sa-runtime` | `4c36dc9a` « the codewatch note_hit guard was a call on the hottest path » | 5 déc |
| `spurs-rc2` | `681fe1fa` « check g_note_on inline at the call site (4.2% of main PPU thread) » | 11 déc |

Les deux écrivent **exactement la même forme** : une fonction hors-ligne
`note_hit_<X>(...)`, et un `inline void note_hit(...) { if
(!g_note_on.load(relaxed)) return; note_hit_<X>(); }`, puis suppriment le test
devenu redondant dans le corps. La seule différence est le nom de la cible :
`note_hit_slow` chez spurs, `note_hit_armed` chez gta.

**Décision** : garder l'implémentation de gta (`note_hit_armed`), parce qu'elle
vient avec `symbols::of` et la suppression de `measure_pattern`, et parce que
c'est celle qui est déjà compilée par deux branches (gta-sa et gta-xbox) plutôt
qu'une. On garde le commentaire de spurs et le saut de ligne final.

### 1.2 Les huit handlers `sceNpTrophy` enregistrés deux fois

| branche | commit | ce qu'il fait |
|---|---|---|
| `gta-sa-runtime` | `b2224a14` | déplace **les dix** handlers vers `sceNpTrophy.cpp` et ajoute `tests/hle_unique.cpp` |
| `hle-conformite` | `2cee6fbb` | supprime **les huit** doublons, laisse les deux autres dans `np.cpp` |

Même comportement pour les huit ; gta **subsume** (il en déplace dix et ajoute le
détecteur qui empêche la récidive).

**Décision** : gta (`b2224a14`) gagne, et son `tests/hle_unique.cpp` reste : c'est
la seule chose qui empêche le bug de revenir.

### 1.3 `cellGameGetSizeKB` — deux corrections, deux arithmétiques

| branche | commit | somme |
|---|---|---|
| `gta-sa-runtime` | `b639eef1` | octets bruts ÷ 1024, `perm.guest_dir` |
| `hle-conformite` | `6a031dcc` + `7d338824` | arrondit **chaque fichier** au KiB, `/dev_hdd0/game/<dir>` |

Celle de hle-conformite est la fidèle (RPCS3 aligne chaque fichier à 1024 avant
de sommer, `File.cpp:2870`, cité par son propre audit
`docs/conformite/audit/sizekb-review.md`).

**Décision** : hle-conformite gagne, avec la garde d'écriture de gta
(`range_mapped(value_ea, 4)`). Le sommeil de 200 ms de budget, qui est une
émulation de latence et non une correction, passe derrière une variable
d'environnement (`PS3BASE_SIZEKB_BUDGET`) pour qu'un titre sur son chemin de boot
puisse ne pas le payer.

### 1.4 « Un non-implémenté ne répond pas CELL_OK » — deux codes différents

| branche | commit | chemin | code |
|---|---|---|---|
| `gta-sa-runtime` | `4b04ce91` | import | `0x8001003F` |
| `hle-conformite` | `94f2cb80`, `5924db5d` | syscall | `CELL_ENOSYS` = `0x80010003` |

Deux sites différents, deux codes différents : après fusion, le même défaut
répond deux erreurs distinctes selon le chemin d'appel.

**Décision** : c'est un vrai conflit de fond, non tranchable sans la console.
`CELL_ENOSYS` est le code que la console documente pour un appel absent ; on
garde **le code syscall de hle-conformite** et on aligne l'import dessus, ce qui
rend les deux chemins identiques. Signalé : si un titre distingue les deux,
c'est cette ligne qu'il faut rouvrir.

### 1.5 Saturation de l'anneau de commandes — deux remèdes au même symptôme

| branche | commit | remède |
|---|---|---|
| `spurs-rc2` | `2331cac9` | soumet et recycle l'anneau, réessaie : **ne perd aucun draw** |
| `gta-xbox-runtime` | `b8dab119`, `b5c9a498` | agrandit le slot à 64 Mio, mais garde `return false` : **perd encore les draws** |

Le message de gta le dit lui-même : 23 657 « ring buffer exhausted in one frame »
avant, 0 après. Il a relevé le seuil, il n'a pas supprimé la perte. spurs a
supprimé la perte.

**Décision** : les deux se composent (voir § 3.1 de `03-conflits.md`) : le
modèle de stockage de gta (slot hôte, `g_slot`) **et** la branche de recyclage de
spurs, qui ne peut alors plus échouer que sur une requête plus grosse qu'un slot.

### 1.6 `cellGameGetParamInt`

`c71d990a` (gta-sa) et `ca880504` (hle-conformite) : résultats identiques sur
tous les cas testés, mais chacun manque une chose — hle-conformite distingue
« clé absente » de « valeur zéro », gta a la garde `range_mapped` sur la sortie.
**Décision** : hle-conformite comme base + la garde de gta. Ni l'un ni l'autre
n'est un sur-ensemble.

## 2. Les 41 paires identiques au patch — ce ne sont pas des doublons

`git patch-id` identifie 41 paires (19 spurs↔lego, 20 ssx↔lego, 2
hle↔lego) avec **la même date d'auteur** : ce sont des rebases, pas des
convergences. Elles ne coûtent rien à la fusion et ne demandent aucune décision.
Elles disent en revanche que `lego-rt` est, sur ces fichiers, un décalage de
`spurs-rc2`/`ssx-rt` — ce qui confirme l'ordre d'intégration (lego après ssx).

`docs/findings/f-immediate-vertices.md` existe en trois exemplaires, **un seul
blob** `f9bff6cc`, toujours étiqueté « Branche spurs-rc2 » sur `ssx-rt` et
`lego-rt`. Un seul document, trois copies, à ne pas compter comme trois travaux.

## 3. Ce que la rumeur annonçait et qui est faux

- « gta corrige le matching texture AA que spurs a corrigé » : **non**. Causes
  différentes. `frontFace`, `texel_to_float`, le cache borné n'existent que sur
  `gta-xbox` ; le matching AA n'existe que sur spurs.
- « les sommets immédiats de spurs et le `command_ring` de gta sont la même
  chose » : **non**, `imv_` vaut 0 sur les deux branches gta, le chemin n'est
  jamais alimenté.
- « les files SPURS de spurs et les gardes EventFlag de gta sont le même
  correctif » : **non**. Portées disjointes.
- « `store_range` de spurs et `commit_if` de gta » : **non**. Le défaut
  « même octets, réservation invalidée » est encore présent chez gta.

## 4. Spécifique à un jeu, caché dans du code commun

| où | quoi | gravité |
|---|---|---|
| `runtime/src/game/profile_gta.cpp` | **aucune garde**, alors que le GLOB `runtime/src/game/*.cpp` est inconditionnel | **bloqueuse** : registre = 1 profil ⇒ sélectionné ⇒ `find_image("gta")` échoue ⇒ `main.cpp:320` `return 1` **avant** de charger `liblv2`. R&C 2, SSX, LEGO ne démarrent plus |
| `recomp/ppu/codegen.py` | `INLINE_HOOK_SITES` : 5 adresses GTA, actives à chaque lift de chaque titre | faible : branches inutiles + 5 avertissements, filtrées par `text_lo..text_hi` |
| `runtime/src/hooks.cpp` | 410 lignes de sondes GTA-SA (`0x3e0798`, `0x628348`, `0xa4e89b`, `0x6287d8`), et 1048 lignes de sondes SSX (`0x1ADBF54`, thread `0x1000014`) | faible : toutes sous `getenv`, bornées par `hook_flag_for()` ; mais c'est du savoir de jeu dans le commun |
| `runtime/src/lv2/sync.cpp:237` (ssx) | ids de condition SSX en dur (`0x86004600`…) | faible, mais à déplacer derrière le profil |
| `runtime/src/gpu/presenter.cpp:617` | titre de fenêtre `L"God of War: Ascension"` — **antérieur aux branches**, corrigé seulement par gta (`9896d1e0`) | cosmétique |

**Décision** : `profile_gta.cpp` est gardé par `#ifdef PS3BASE_PROFILE_GTA`, et
la macro n'est définie que par la cible UWP (le seul build qui est GTA). C'est la
même forme que `profile_gowa.cpp`, qui est déjà ainsi. Les sondes restent (elles
sont inertes sans variable d'environnement) mais sont nommées comme dette dans
`04-bascule.md`.
