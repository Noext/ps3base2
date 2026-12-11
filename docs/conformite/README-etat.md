# Chantier conformite HLE -- etat pour reprendre

Branche `hle-conformite`, HEAD `f3b909eb`, **16 commits devant `unifie`**, arbre
propre (4 journaux non suivis : `bgdl_test.log`, `reasons_test.log`,
`rsx2_test.mirror.log`, `unresolved_import.log`). Date : 2026-12-11.

## 1. Ce qui est ferme, et sa preuve

| quoi | chiffre | preuve |
|---|---|---|
| imports des 4 jeux | **558 distincts, 0 sans reponse** : 322 corps, 22 refus nommes, 214 servis par une image liftee | `docs/conformite/data/console-map.json` ; compte du code au tip dans `docs/progress.md` |
| ecarts | **62 lignes, 59 soldees, 3 ouvertes** (3.1 cxml, 10.4 cellFont, 9.1 SPU) | `docs/conformite/01-ecarts.md`, `audit/correspondance-finale.md` |
| LLE des 3 ports | 6 modules, chaque NID importe resout vers un OPD dont le corps est lifte ; 1 342 exports | `audit/lle-apres-lifts.md`, `audit/lle-trois-ports.md` |
| sandbox | `hle-conformite-xl` : 133 cibles, **129 vertes, 0 echec d'assertion, 4 004 601 checks**, 4 sans verdict pour dependance absente (wgpu, `refs/`, `out/ppu`) | `audit/rapport-final.md` §7 |

Le gate d'exports reste rouge pour 5 imports preexistants (`libsre`,
`libgcm_sys`, `libvdec`, `libspurs_jq`, `libsail` NID `0x15`), aucun imputable
aux lots recents.

## 2. Les trois derniers lots

**Lift des 5 modules medias** (port lego, commit `b5455d1`). `libsail`
importait 48 fonctions de modules sans fournisseur ; cinq images les couvrent :
`libpamf` 16, `libapostsrc_mini` 5, `libvpost` 4, `libmp4` 1, `libsail_avi` 1 =
**27 imports fermes**. Elles sont dans `files.firmware` et dans
`lift/ppu/table.cpp`, bases `0x3f000000` a `0x43000000`. Imports morts de
`libsail` : **48 -> 21**.

```
python3 tools/check_export_coverage.py \
  /root/Dev/ps3/ports/ps3-port-lego-avengers/lift/ppu/table.cpp \
  --root /root/Dev/ps3/ports/ps3-port-lego-avengers --imports
libsail          139   139     0     0     0     0     21
```

Dossier de mesure : `/tmp/opencode/work/lift5/` (`lift.log`, `manifest.json`,
`nids.md`, les 5 `.elf` et `.inv.json`). Le detail des 48 est dans
`audit/libsail-transitif.md` §0-§5.

**Revue par mutation** (17 suites recentes, une mutation plausible par suite,
compilation et execution sous `machine_lock`). Tour principal : **17 mordent,
0 trou**. Second tour : **3 trous** ; **2 fermes** dans `a47ea7fa` --
`vdec_codec` comparait l'attribut attendu a la sortie de `write_attr`, donc
`kCmdDepth = 8` passait 79/79 (desormais litteraux, **82 checks**) ;
`spu91_test` comparait `BUDGET` a lui-meme, donc `8 -> 3` passait 75/75
(epingle a 8, **76 checks**). Reste ouvert : `celp_handlers`, qui ne lit jamais
le journal de refus -- budget de log a zero passe toujours 50/50. Rapport
complet : `/tmp/opencode/fiches/mutations-tests.md`.

**Docs perimees** (`82fd2f40`). **33 fiches** d'audit portent une note datee a
l'endroit ou le code les a contredites, sans reecriture ; table complete
(fichier | affirmation | etat reel | source) dans
`docs/conformite/audit/docs-perimes.md`, qui releve aussi quatre observations
hors documents (pseudo-cle `cellCelpEnc::export` dans le comptage,
`syscall_table.h` marquant encore 821/822 non implementes).

## 3. Ce qui reste

- **21 imports medias de `libsail`** : `cellDmux` 13 et `cellAdec` 8. Bloquants
  par des **imports de donnee**, pas par le cout : `audit/data-import-lifter.md`
  (lifter de 28 refs, toutes `type=1` en segment `-WR`), et le fournisseur
  `libdmuxpamf` est liftable tel quel (59 fonctions, 21 imports tous servis,
  `unimplemented: []`). `cellAdec` demande 26 variables sur 23 modules de codec,
  dont 9 sans fournisseur : `audit/adec-faisabilite.md`.
- **`celp_handlers`** : lire le journal (une ligne WARN par export portant le
  nom et `CELL_ENOSYS 0x80010003`), sur le modele de `tests/bgdl_handlers.cpp`.
- **Hors perimetre, mesure** : cxml et cellFont/cellFontFT/cell_FreeType2 = 0
  import sur les 4 jeux ; SPU commande/canal inconnus seulement journalises
  (`PS3BASE_SPU_STRICT_CHANNELS=1` en opt-in) ; AVC reel = lot separe.

## 4. Fusion

Rebaser puis `git merge --ff-only`, jamais de merge commit. Reserve connue :
`d0d73f71` ne compile pas seul (il inclut `runtime/vdec_codec.h`, livre par
`e5c15382`) -- fusionner le bloc, pas de cherry-pick commit par commit. Les
hashes cites dans certaines fiches viennent d'histoires reecrites ; seuls les
commits de `git log unifie..HEAD` font foi (16).
