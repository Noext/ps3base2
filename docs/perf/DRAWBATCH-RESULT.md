# DRAWBATCH-RESULT — analyse pré-câblée de la session `drawbatch-0329` (aucun verdict tant que la session n'a pas produit ses deux bras)

> Gabarit prêt à compléter dès la fin de session. Session : `drawbatch-0329`
> (BA 480 s, A=`frames-hist-2332` `fbb1c43f…`/63591936, B=`drawbatch-0329`
> `352d4696…`/63601152, `ly-@0.20:25`, `--probe frames-hist`).
> **Ne pas toucher** au dossier de session tant qu'il tourne ; lire
> `…/B/nav.log` (puis `…/B/ps3base.log`) en **copie** (`/tmp/opencode/…`).

## 1. Levier : fusion confirmée ou refusée ? (log B, `nav.log` puis `ps3base.log`)

Relevé **sur copie** (session en cours au moment de la préparation) :
`build: id drawbatch-0329` présent, `sessionframes armed` présent,
**0 ligne `drawbatch: merged=…`** et **1 seul refus journalisé**
(`drawbatch refused (state): different pipeline`, t≈14,2 s), manche B
avortée avant le monde (flips figés à 241, `ABORT: monde non atteint`,
restauration `c36ba73b` prouvée en flux, aucun `frames.bin`).
Interprétation du relevé partiel : **pas de preuve de fusion à ce stade** —
`drawbatch:` n'est émis qu'à chaque fenêtre de 5000 draws
(`kDbWindow=5000`, `wgpu_backend.cpp:4914/4938`, appelé à l'intake quand
`g_draw_count % 5000 == 0`) ; un run arrêté avant 5000 draws (ou avant
toute émission) ne laisse peut-être aucune ligne compteur. Les refus
sont bornés à 20 lignes par classe : au-delà, seul le compteur parle.
Ce relevé ne conclut donc ni `merged>0` ni `merged=0` ; il faut la manche
complète (fenêtre 20 s dans le monde).

À compléter dès la fin (manche B complète) :

| Compteur (log B) | Valeur finale |
|---|---|
| `drawbatch: merged=` | _à compléter_ |
| `drawbatch: emitted=` | _à compléter_ |
| `drawbatch: refused=` | _à compléter_ |
| `drawbatch: saved_calls=` (= `DrawIndexed` évités, ≈ `merged−emitted`) | _à compléter_ |
| ruptures `state / size / other` | _à compléter_ |

Diagnostic si `merged=0` sur manche complète :

- `other` dominant avec « BG cache off » → cache BG inactif en manche B
  (`bg_cache_enabled()` faux : refus systématique `per-draw groups cannot
  share dyn offsets`) ; levier **disculpé sans effet image**, session à
  refaire avec `PS3BASE_WGPU_BG_CACHE=1` effectif dans le processus Xbox.
- `state` dominant (« different pipeline », « different shader hash »,
  uniforms/groupe/offsets différents) → état RSX réellement changeant
  entre draws contigus ; fusion rare par nature du contenu, levier
  **inactif par inadéquation au trafic**, pas un bug.
- `size` dominant → bornes dépassées (64 draws/batch, 1 MiB d'index,
  4 MiB de sommets/slot) ; fusion plafonnée par construction.

## 2. Commandes exactes (fenêtre 20 s `ly-@0.20:25`)

```sh
SESS=/root/Dev/ps3/xbox-proof/fair-session-drawbatch-0329

# Distribution vb/image appariée sur les draws (fenêtre marche par défaut)
python3 /root/Dev/ps3/moteur/scripts/xbox-vb-dist.py --match-draws 10 "$SESS"

# ≥3 vb / ≥4 vb ajustés à charge de référence 1000 (verdict principal)
ulimit -v 2000000
python3 /root/Dev/ps3/moteur/scripts/xbox-load-adjusted.py --reference-load 1000 "$SESS"

# Δ draw ms/img B−A (mécanisme, IC95 bootstrap blocs)
python3 /root/Dev/ps3/moteur/scripts/xbox-record-delta.py "$SESS"

# Coût par draw µs/draw + décomposition coût vs nombre
python3 /root/Dev/ps3/moteur/scripts/xbox-drawcost.py "$SESS"
```

Variantes manches isolées si un bras est inexploitable :
`xbox-record-delta.py --arms "$SESS/A" "$SESS/B"`,
`xbox-drawcost.py --arms "$SESS/A" "$SESS/B"`.

## 3. Contrôle pixel (obligatoire, avant tout verdict de gain)

Une fusion fautive (slots épars, offsets dynamiques divergents, ordre de
compositing inversé, indices mal décalés) se voit à l'image alors que les
compteurs vb/draw peuvent s'améliorer. **Si
`xbox-capture-diff.py` dit `divergent`, le levier est rejeté même avec un
gain chiffré.**

```sh
python3 /root/Dev/ps3/xbox-proof/scripts/xbox-capture-diff.py \
  --a "$SESS/A" --b "$SESS/B" --check
# exit 1 dès qu'une paire (t0/t20) est `divergent` ⇒ levier rejeté
```

Résultat : _à compléter_ (`identical` / `divergent` + écart max).

## 4. Tableau des résultats (à compléter)

Fenêtre équité A=_s_ B=_s_ (écart _%_, invalide si >10 %), draws/flip OK si ≤25 %.

| Bras | charge (draws/img fenêtre) | ≥3 vb brut | ≥3 vb @1000 | ≥4 vb brut | ≥4 vb @1000 | draw ms/img | µs/draw |
|---|---:|---:|---:|---:|---:|---:|---:|
| A (`frames-hist-2332`) | _à compléter_ | _à compléter_ | _à compléter_ | _à compléter_ | _à compléter_ | _à compléter_ | _à compléter_ |
| B (`drawbatch-0329`) | _à compléter_ | _à compléter_ | _à compléter_ | _à compléter_ | _à compléter_ | _à compléter_ | _à compléter_ |
| Δ B−A | _à compléter_ | _à compléter_ | _à compléter_ | _à compléter_ | _à compléter_ | _à compléter_ | _à compléter_ |

Charge tardive inexistante (fenêtre 20 s) : moyenne fenêtre, comme
`COUNTERBATCH-RESULT.md`. Ajusté@1000 = brut + pente·(1000−charge),
pente intra-manche (`xbox-load-adjusted.py` ; `indéterminée` si pas de
pente). Δdraw IC95 : _à compléter_ (seuil usuel : IC excluant 0 et
≥1 ms/img). Compteurs levier : `merged/emitted/refused/saved_calls` =
_à compléter_ (§1). Fenêtre effective = flips fenêtre (±10 % sinon invalide).

Invalidateurs (à cocher) : `sessionframes armed` absent · `frames.bin`
absent ou `hist_source=log-averaged` · `hist_total` ≠ flips fenêtre ·
fenêtre divergente >10 % · build-id mismatch · `drawbatch:` absent ·
`merged=0` non expliqué · `CHARGE HORS BANDE` · `DEVICE LOST`/crash ·
restauration non prouvée (exit 3) · draws/flip divergents >25 % ·
pixel `divergent` (§3).

## 5. Verdict attendu (3 lignes, à valider sur les chiffres)

1. **Actif + gain** : `merged>0` avec `saved_calls>0`, captures
   `identical`, Δ ≥3 vb @1000 et/ou Δdraw en baisse IC95<0 (≥1 ms/img) →
   **lever conservé**.
2. **Actif + neutre** : `merged>0` mais Δ ajustés/Δdraw IC95 incluant 0
   (ou < seuil) → **lever neutre** (comme `counterbatch-0320`), clos sans
   suite sauf re-test encadré.
3. **Inactif** : `merged=0` (ou refus massif non expliqué) sur manche
   complète → **lever disculpé sans effet image** ; si cause `other`
   « BG cache off », relancer avec cache BG prouvé actif avant tout verdict.

Conclusion (à compléter) : _actif+gain / actif+neutre / inactif — retenu : …_
