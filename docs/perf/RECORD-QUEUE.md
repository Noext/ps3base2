# RECORD-QUEUE — file GTA `record` (17,7 ms des 24,6 ms de `draw`), aucun run

Objectif final : **≥3 vb ≈ 0 en marche** ; jalon : 0 ≥4 vb, jamais présenté comme atteint.
Verrou : LEGO en session depuis 03:11:25 (~03:41) — ne rien prendre avant `free`.
Relu en flux (13/12, NAS //192.168.100.100/xbox-dev `_candidates/gta`, `smbclient get … /dev/stdout` +
`scripts/xbox-hist-verify.py smb:…`, aucune DLL copiée, aucun run) contre `RECORD-PLAN` (rangs 1–3)
et `RECORD-BREAKDOWN` (`5ab4a3b4`, hors HEAD : bind_for 3,8 ms, flush `stageu` 5,0 ms).

## Les 6 déjà bâtis, jamais testés — sonde relu en flux

| Rang | build-id (branche@commit, base `76ae9448`) | md5 court / taille (o) | Sonde `sessionframes` (`xbox-hist-verify.py`) | Testable `--probe` ? |
|---|---|---|---|---|
| 1 | `pipememo-2128` (patch NAS `pipememo-2128.diff`, commit JSON `470d1268` absent du clone) | `ed57b31b` / 63579648 | **ABSENTE** 0/0/0, exit 2 | Non — rebuild hist ; gain attendu ≈0 (`SetPipeline` déjà élagué 0.8.262.0, BREAKDOWN) |
| 1 | `bindmemo-2142` (`perf/bindmemo@cba98c07`) | `faf1af27` / 63580160 | **ABSENTE** 0/0/0, exit 2 (`bindmemo:` oui) | Non — rebuild hist (`bind:` rare, `dyn` change par draw) ; à distinguer de `statememo` **écarté (inopérant)** : offsets du ring croissants ⇒ `saved=0` par construction (cf. `STATEMEMO-DEAD.md`) |
| 2 | `unifone-hist-2332` (`perf/unifone-hist@dc857a18` = `8eee2f81`+hist) | `ab65a9a4` / 63593984 | **ARMABLE** exit 0 (`sessionframes` 3/1, `armed` 2/0) | **Oui — seule prête maintenant** |
| 2 | `texmemo2-2134` (`perf/texmemo2@aa8d7179`) | `a0e5b18b` / 63581184 | **ABSENTE** 0/0/0, exit 2 (`PS3BASE_TEX_MEMO` oui) | Non — rebuild (branche `texmemo2-hist` prête, §en cours) |
| 3 | `vslots2-2156` (`perf/vslots2@e04b696b`) | `aaa60b32` / 63578624 | **ABSENTE** 0/0/0, exit 2 | Non — rebuild hist **+ préflight JSON absent à rejouer** |
| 3 | `ringbatch-2137` (`perf/ringbatch@330f6d16`) | `dfbdea2c` / 63579648 | **ABSENTE** 0/0/0, exit 2 | Non — rebuild hist |

Bras A partout : `frames-hist-2332` (`fbb1c43f067fded4ce823aa051a0584a`, 63591936 o,
ARMABLE relu en flux : `sessionframes` 3/1, `armed` 2/0). Sans sonde côté B,
`--probe frames-hist` refuse et il n'y a pas de `frames.bin` → session invalide
pour les deux chiffres vb. Un seul mémo en pile à la fois (chevauchement bind).

## Rebuild à faire (les 5 ABSENTES)

Sur la branche du levier, base `76ae9448` : appliquer le patch histogramme portable
versionné `docs/perf/hist-portable.patch` (59 666 o ; `76ae9448..` =
`c96b3134+08d3889e+6f405d1b+4893cf96+a0615e78+26b5b47b` + gate, `HIST-PORTABLE.md`) :

```sh
git checkout <branche-levier>          # pipememo : appliquer pipememo-2128.diff (NAS) sur 76ae9448
git apply docs/perf/hist-portable.patch
# conflit wgpu : git apply --exclude=runtime/src/gpu/wgpu_backend.cpp, puis encadrer le
# submit par submit_begin()/submit_end(...) en gardant la ligne du levier (HIST-PORTABLE)
# → build scellé : déposer <id>-hist-<n>.dll + .json (md5/taille/commit/build-id, préflight
#   rejoué pour vslots2), puis prouver : xbox-hist-verify.py smb:_candidates/gta/<id>-hist-<n>.dll ⇒ ARMABLE exit 0
```

Modèles déjà committés ainsi : `unifone-hist@dc857a18`, `texmemo2-hist@bd2ee4d2`, `ringmap@cc4c0ed2`.

## Commande exacte — 8 min, une candidate, A contemporaine

Prérequis bloquant : `aa-noise.json` **valide** (`pas-de-biais`/`bruit-mesure`) pour
`--require-aa`. Les deux fichiers relus (`fair-session/aa-noise.json`,
`sessions/20261212-2312-aa2/aa-noise.json`, Δfps 9,48 %) sont `biais-suspect` ⇒ refusés :
relancer d'abord `--aa` (BA ramène à 2 manches ; ABA/ABBA encadre la dérive), même tour.
`FAIR_VPAD_FILE` absent ⇒ repli script `WALK_SCHED ly-@0.20:62`, inchangé.

```sh
# --dry-run d'abord partout (exit 2 = rien touché), puis réel ; BUDGET=480 s = 8 min (BA, 2 manches)
cd /root/Dev/ps3/xbox-proof && BUDGET=480 \
A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a \
A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 \
B_MD5=ab65a9a4cc88b046193827d8ca2c5d1c B_SIZE=63593984 EXPECT_B_ID=unifone-hist-2332 \
./scripts/xbox-fair-ab-session.sh --probe frames-hist --require-aa --order BA \
  'smb:_candidates/gta/unifone-hist-2332.dll' unifone-hist
```

Gabarit des 5 rebuilds (même ligne, un seul à la fois ; md5/taille relus du JSON NAS du
build scellé, jamais devinés) : remplacer `B_MD5/B_SIZE/EXPECT_B_ID`, la source
`smb:_candidates/gta/<id>-hist-<n>.dll` et le tag. Durée : **8 min** (`BUDGET=480`, BA) ;
ABBA 960 s seulement si la dérive est ambiguë. Classe pixel du levier avant lecture des % :
mémos P1 (contre-épreuve kill-switch), `texmemo2`/`ringbatch`/`vslots2` P2.

## Verdict exigé (3 lignes, fenêtre `ly-` +5,2→+62,2 s, n)

```
vb : ≥3 vb A=x% (k/n) vs B=y% (k/n) — Δ=… pts IC95 […] [source=…]
vb : ≥4 vb A=… vs B=… — Δ=… pts IC95 […]
verdict : … — objectif final ≥3 vb ≈ 0 ; jalon 0 ≥4 vb, jamais présenté comme objectif atteint
```

Plus le compteur du levier (`saved/emitted`, reserves…) et `Δ draw ms` (IC95 exclut 0, ≥1 ms/img).

## En cours (à ajouter dès livraison)

| Variante | État relu | Reste à faire |
|---|---|---|
| `ringmap` | `perf/ringmap@cc4c0ed2` (03:18, ring `mappedAtCreation` + hist portable committé) ; **aucune DLL NAS** (`*ringmap*` absent) | Build scellé + dépôt NAS/JSON, preuve ARMABLE, puis `--probe` (gain estimé 1,5–2,5 ms/img) |
| `texmemo2-hist` | `perf/texmemo2-hist@bd2ee4d2` (03:20) ; **aucune DLL NAS** (`*texmemo2-hist*` absent) ; `texmemo2-mech` gelé distinct | Build + dépôt ; remplace `texmemo2-2134` en `--probe` |
| `drawbatch` | `RECORD-PLAN` rang 4 ; **aucune branche/commit/worktree** | À construire : coalescer les draws contigus de même état (offset index recalé) + hist portable dès la conception |
| `counterbatch` | `perf/counterbatch@76ae9448` = base seule (**0 commit**) | À construire : compteurs/verrous en fin de chunk seulement + hist portable dès la conception |

## Règles de session

- **Tour** (`TURN-RULES.md`, `turn_guard_check gta` avant verrou) : nouvelle GTA seulement si
  l'autre équipe a rendu `free` depuis, ou console libre ≥5 min ; jamais d'override, jamais de
  retry/boucle — verrou pris = arrêt propre (exit 2, tracé).
- **8 min = une candidate** (`BUDGET=480`, BA) : jamais deux leviers dans la même prise.
  La référence est **contemporaine** : A=`frames-hist-2332` dans la même session
  (`--probe frames-hist`), `frames.bin` GFRM1 exigé par manche — sans A contemporaine
  ou sans `frames.bin`, la session est invalide, quel que soit le Δ lu.
