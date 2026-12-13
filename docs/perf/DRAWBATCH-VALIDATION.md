# DRAWBATCH-VALIDATION — `drawbatch-fix-0525` avant toute mesure (aucun run, aucune console)

> Bras B candidat : `drawbatch-fix-0525` (`03e08663f5c976d2e0c74945a66a234a`,
> 63601664 o), correctif du crash de `drawbatch-0329` (`352d4696…`, 63601152 o) —
> détail dans `VARIANT-DRAWBATCH-FIX.md` (indexation `attr_slot` au lieu du slot
> de bind dense, bind groups gardés contre la libération avant émission, garde
> anti-récursion, caps cumulés par unité allouée). **Valider `-fix-0525` avant
> toute mesure vb/draw** : tant que le démarrage n'est pas prouvé, aucun Δ n'a de
> sens.

## Séquence en escalier (chaque marche conditionne la suivante)

1. **(a) L'app atteint le monde** — navigation B complète, fenêtre 20 s
   `ly-@0.20:25` produite (flips non figés, pas d'`ABORT: monde non atteint`).
   C'était le crash de 0329 (« arrêtée pendant la nav B », flips figés à 241,
   aucun `ps3base.log`) : `drawbatch-0329` ne prouvait ni fusion ni non-fusion.
2. **(b) `drawbatch: merged>0` et `emitted>0`** dans `ps3base.log` manche B
   (fenêtre 5000 draws, `kDbWindow`) — fusion réelle et émise, pas seulement
   tentée. `saved_calls` cohérent avec `merged−emitted`.
3. **(c) Contrôle pixel B vs A** — `xbox-capture-diff.py --check` sur les paires
   t0/t20 : **aucun `divergent`**. Une erreur de fusion résiduelle (slots,
   offsets dynamiques, ordre de compositing) se voit à l'image alors que les
   compteurs vb/draw peuvent s'améliorer ; tout `divergent` rejette le levier.
4. **(d) Seulement ensuite** les vb (`xbox-vb-dist.py --match-draws`,
   `xbox-load-adjusted.py --reference-load 1000` : ≥3 vb et ≥4 vb ajustés) et
   `Δ draw` (`xbox-record-delta.py`, IC95 bootstrap blocs).

## Points d'arrêt

- **App ne démarre pas / monde non atteint** : inutile de mesurer. Restaurer
  `c36ba73b` (prouvé en flux, exit 3 = arrêt), relire le log B (copie) : le
  correctif n'a pas tenu — backport ou re-fix avant toute nouvelle session.
- **`merged=0`** sur manche complète : chercher la cause dans les ruptures
  avant de conclure (voir §compteurs) ; jamais « levier inactif » sans rupture
  lue. **Aucune** ligne `drawbatch:` sur manche complète = manche tronquée ou
  levier désactivé (`PS3BASE_DRAW_BATCH=0`), pas un verdict.

## Compteurs à lire (`drawbatch: … saved_calls=… (window: … state=S size=Z other=O)`)

| Compteur | Signification |
|---|---|
| `merged` | draws absorbés dans un batch (candidats à la fusion) ; `>0` requis à l'étape (b) |
| `emitted` | batches réellement émis en un seul `DrawIndexed` ; `>0` requis, sinon rien n'a été fusionné à l'écran |
| `refused` | draws rejetés de l'intake (retombés sur le chemin historique, après flush du batch en attente) |
| `saved_calls` | `DrawIndexed` évités (≈ `merged−emitted`, doit rester cohérent) |
| `state` | refus d'état : pipeline/shaders, uniforms (contenu ou taille), bind group ou offsets dyn différents, blend, base_vertex, slots non pleins — état RSX réellement changeant entre draws contigus |
| `size` | refus de bornes : 64 draws/batch, 1 MiB d'index recollé, 4 MiB de sommets/slot (cap cumulé dans l'unité allouée) |
| `other` | refus divers : « BG cache off » / per-draw groups hors cache BG, env `SPARSE_SLOTS`/`ALIAS_SLOT`/`CONST_ATTR`/`SKIP_UNTEXTURED`, cible instable, buffer nul, `dyn_count ≠ 4` — **dominant avec « BG cache off » = cache BG inactif, levier disculpé sans effet image** (relancer avec `PS3BASE_WGPU_BG_CACHE=1` effectif, posé par le build) |

Refus journalisés bornés à 20 lignes/classe : au-delà, seuls les compteurs
parlent. Lignes à surveiller en nombre : `batch emitted without BG cache`,
`batch fallback: segment vertex buffer missing`,
`capture reported unexpected dyn count` — capture rejouée à tort.

## Interdits

- **`drawbatch-0329` (`352d4696…`) reste interdite** jusqu'à ce que
  `-fix-0525` prouve le démarrage (étape a) : ne pas la relancer « pour
  mesurer », même en bras A — le crash nav B la disqualifie.
- Ne pas lire `Δ draw`/vb avant les étapes (a)–(c) vertes ; ne pas conclure
  `merged=0` sans rupture expliquée ; ne pas toucher au dossier de session
  tant qu'il tourne (lire `…/B/nav.log` puis `…/B/ps3base.log` en copie
  `/tmp/opencode/…`). Kill-switch : `PS3BASE_DRAW_BATCH=0` = historique exact.

## Commande de session détachée (dry-run d'abord, ~8 min)

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' \
A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 \
B_MD5=03e08663f5c976d2e0c74945a66a234a B_SIZE=63601664 EXPECT_B_ID=drawbatch-fix-0525 \
WALK_SCHED='ly-@0.20:25' CHARGE_BAND=999 BUDGET=480 \
./scripts/xbox-session-detached.sh --owner gta --tag drawbatch-fix \
./scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
'smb:_candidates/gta/drawbatch-fix-0525.dll' drawbatch-fix-0525
```

BA, BUDGET=480 → ~8 min. Contrôle pixel ensuite (étape c) :

```sh
python3 /root/Dev/ps3/xbox-proof/scripts/xbox-capture-diff.py \
  --a /root/Dev/ps3/xbox-proof/fair-session-drawbatch-fix/A \
  --b /root/Dev/ps3/xbox-proof/fair-session-drawbatch-fix/B --check
```
