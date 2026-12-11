# Basculer sur `unifie`

`unifie` est la branche locale d'intégration : elle part de `main`
(`78853439`) et fusionne, une par une, les branches actives. Aucune branche
source n'est réécrite ; chaque fusion est un `--no-ff` qui garde l'historique.

## 0. La règle, pour tout le monde

**Un correctif de code commun va sur `unifie`.** Une branche de jeu ne garde que
ce qui est propre à son jeu : une adresse invitée, une sonde conditionnée par
`getenv`, un profil, un chemin de données.

Concrètement :

| ce que vous corrigez | où ça va |
|---|---|
| `runtime/src/gpu/*`, `runtime/src/lv2/*`, `runtime/src/hle/*`, `runtime/include/*`, `runtime/src/spu/*`, `tests/*`, `CMakeLists.txt` | `unifie` |
| une sonde `getenv` sur une adresse de **votre** jeu | votre branche (ou le profil du jeu) |
| une entrée dans `runtime/src/game/profile_<jeu>.cpp` | votre branche, derrière `#ifdef PS3BASE_PROFILE_<JEU>` |
| un document de `docs/findings/` sur une mesure de votre jeu | votre branche |
| `prive/outils-licences` | **jamais** dans `unifie` |

Si vous corrigez dans `runtime/`, votre correctif doit être proposé à `unifie`
le jour même, pas recopié par `cherry-pick` chez les autres. C'est ce que le
banc de test a payé : trois `cherry-pick` de `spurs-rc2` dans `banc-rt`, puis
leur retrait (cf. `00-etat.md` § 4), pour un rendu qu'une base commune aurait
donné gratuitement.

## 1. Procédure, par agent

### 1.1 R&C 2 (`spurs-rc2`)

```
git fetch                      # rien à récupérer, tout est local
git checkout -b spurs-rc2-sur-unifie unifie
git merge --no-ff spurs-rc2
```

Ce qui change pour vous : `gpu/ring.cpp` utilise maintenant le stockage hôte de
la branche Xbox (`g_slot`, `g_ptr`) **et** votre recyclage ; votre `if
(!g_buffer && !create())` est devenu `if (!g_ptr && ...)` et vos bornes
`RING_SIZE` sont devenues `g_slot`. `codewatch` garde la version de gta
(`note_hit_armed`) : votre `note_hit_slow` disparaît, le comportement est
identique. `presenter.cpp` élargit `buffers` à 256 : plus de `id >= 8`.

Vos 33 commits propres à `spurs-rc2` (au-delà de `819d001e`) sont dans `unifie`.
Ne re-`cherry-pick` rien : tout y est.

### 1.2 SSX (`ssx-rt`)

```
git checkout -b ssx-rt-sur-unifie unifie
git merge --no-ff ssx-rt
```

`ssx-rt` contenait `spurs-rc2` jusqu'à `819d001e` ; `unifie` contient les deux,
donc la fusion ne rapporte que vos 91 commits propres et ne conflicte que sur
`lv2/fs.cpp` (on garde `sys_fs_access` de gta, votre `LOG_INFO` est réappliqué)
et `cellSpurs.cpp` (vos corps `_cellSpursLFQueue*` sont gardés, les 22
`ret(...); return;` sont restaurés en `return ret(...)`, cf. § 1.6).

Vos 1048 lignes de sondes dans `hooks.cpp` restent. Elles sont inertes sans
`getenv`, mais elles sont de la dette : à terme elles vont dans
`runtime/src/game/profile_ssx.cpp`, pas dans le fichier commun.

### 1.3 LEGO Marvel (`lego-rt`)

```
git checkout -b lego-rt-sur-unifie unifie
git merge --no-ff lego-rt
```

`cellSaveData` : `unifie` prend la version de `hle-conformite` comme base. Votre
`a2f9d4c6` est déjà un cherry-pick de son `3939a9c6` ; votre `22e4f768` (le
callback `stat`) est porté sur sa signature plus récente. Vos
`cellNetCtl`/`cellMouse`/`cellMusicDecode`/`cellSearch` restent tels quels.

`lego-rt` ne doit plus cherry-picker de `hle-conformite` : `unifie` la contient.

### 1.4 GTA SA Xbox / WebGPU (`gta-xbox-runtime`)

```
git checkout -b gta-xbox-sur-unifie unifie
git merge --no-ff gta-xbox-runtime
```

Deux choses changent, et une seule est un vrai changement de code :

1. `runtime/src/game/profile_gta.cpp` est sous `#ifdef PS3BASE_PROFILE_GTA`,
   macro posée par la cible UWP (`PS3BASE_BUILD_UWP_DLL`). Le build console ne
   voit aucune différence ; les quatre autres titres cessent de sortir en
   `return 1` avant `liblv2`.
2. `presenter.cpp` : le retrait des gardes `id >= 8` est conservé, mais
   `DisplayBuffer buffers[8]` devient `[256]`. `lv2/rsx.cpp` passe `a3 & 0xFF` :
   la garde protégeait d'un débordement, l'élargissement le supprime pour de bon.

Le `set(WGPU_DIR ...)` dupliqué est retiré (un seul, défaut
`third_party/wgpu-native`).

Vos corrections validées sur la console (frontFace, `texel_to_float`, cache
borné, plein écran) sont intactes : aucune n'a été touchée.

### 1.5 GTA SA PC (`gta-sa-runtime`)

```
git checkout -b gta-sa-sur-unifie unifie
git merge --no-ff gta-sa-runtime
```

Quasi vide : `gta-xbox` contenait 385 de vos 396 commits. Il reste vos 11
derniers, dont `b2224a14` (les huit `sceNpTrophy` enregistrés deux fois, avec
`tests/hle_unique.cpp`), `a055730a` (`cellGameGetDiscContentInfoUpdatePath`),
`a83a664c` (`cellJpgDec`), et les trois outils de détection.

### 1.6 Conformité des services (`hle-conformite`)

```
git checkout -b hle-conformite-sur-unifie unifie
git merge --no-ff hle-conformite
```

`cellGame` : votre `GetParamInt` gagne, avec la garde `range_mapped(value_ea, 4)`
de gta ; votre `GetSizeKB` gagne aussi (traduction hôte, budget écoulé,
`increment(ec)`), mais son sommeil de 200 ms passe derrière
`PS3BASE_SIZEKB_BUDGET` pour qu'un titre sur son chemin de boot ne le paie pas.
`cellSaveData` : votre version est la base.

Le défaut « un non-implémenté répond `CELL_OK` » : `unifie` garde
`CELL_ENOSYS` (`0x80010003`), le code de la console, et aligne le chemin import
dessus. Si un titre distingue `0x8001003F`, c'est la ligne à rouvrir — c'est
signalé comme conflit non tranchable sans la console.

### 1.7 Banc de test (`banc-rt`)

```
git checkout -b banc-sur-unifie unifie
git merge --no-ff banc-rt
```

C'est le gain le plus direct : le banc n'a plus à cherry-picker le GPU. Ses
8 commits (bench_events, build_id, pad_commands, OSD, snapshot de présentation)
sont additifs ; les conflits attendus sont dans le tronc CMake et `main.cpp`.

Après la bascule, retirer de sa base tout `cherry-pick` de `spurs-rc2` : le
contenu est arrivé par la fusion, et un doublon de correctif GPU dans le banc
redevient un correctif divergent.

## 2. Ce qui n'est pas dans `unifie`

- `prive/outils-licences` : outils de licence, sur une branche privée, jamais
  fusionnée. Le `.gitignore` de `unifie` refuse `.rap .rif .act .idps` (repris de
  `discovery-split-interior`).
- `web-perf-2` : fork de `main` à `acf35919`, 258 commits de `main` manquants,
  exploration WebAssembly d'un autre titre. À traiter dans son propre chantier.
- `lift-rs` : contenu dans `spurs-rc2`, donc dans `unifie`.

## 3. Ce qui reste à faire après la bascule

1. `runtime/src/hooks.cpp` porte 1048 lignes de sondes SSX et 410 lignes de
   sondes GTA. Inertes sans variable d'environnement, mais ce sont des adresses
   de jeu dans un fichier commun : elles vont dans les profils.
2. `recomp/ppu/codegen.py` garde `INLINE_HOOK_SITES`, 5 adresses GTA actives à
   chaque lift de chaque titre. Filtrées par l'étendue de texte, donc sans
   dégât, mais elles appartiennent au profil GTA.
3. `presenter.cpp` garde le titre de fenêtre `L"God of War: Ascension"` sur
   `main`. gta le corrige (`9896d1e0`) ; cette correction est dans `unifie`.
