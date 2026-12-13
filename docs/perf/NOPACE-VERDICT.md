# NOPACE-VERDICT — grille/pacing cause-t-elle les images à ≥4 vb ?

Session `fair-session-nopace-hist-0124/` (en cours, **ne pas toucher** ;
toute lecture ci-dessous se fait sur copie). Discriminateur : bras B
`nopace-hist-0124` (`PS3BASE_NOPACE` actif, grille 59,94 Hz supprimée)
vs bras A témoin, même fenêtre `marche`, même machine/minute. Le
verdict se calcule sur la **distribution des vblanks par image**, pas
sur le gap moyen.

## 1. Source des vb — constat (vérifié sur le code, pas sur un run)

`xbox-vb-dist.py` (priorité auto : `gvbs` > `log` > `gap` > `csv`)
sait lire cette session, mais **pas en source exacte** :

| Source | Présente ici ? |
|---|---|
| `gvbs` — `frames.bin` GFRM1 apparié GVBS1 (`<4q3q2Q2I`) | **Non.** `nopace-hist` = `perf/nopace` (`de0ac661`) + patch hist portable (`10569925`) : `rsx_renderer.cpp` écrit GFRM1 seul, aucun émetteur GVBS1 dans l'arbre. GVBS1 vit sur `perf/vblanksync` (`f7e44b82`), hors pile. |
| `log` — `framebudget: … vb=N` | **Non.** Aucun émetteur `framebudget` dans `runtime/src` de cette pile (grep vide, vérifié). |
| `gap` — GFRM1 seul, `vb = round(gap/16,6667 ms)` | **Oui — source retenue.** Étiquetée « estimé », jamais présentée comme exacte. |
| `csv` — `frametimeline.csv` gap_ms | Repli équivalent (même estimation, span complet). |

Acceptabilité : **conditionnelle**. L'estimation `gap` classe mal
26 % des images vs tick exact sur la référence B (`framebudget-hist-0117` :
3 vb 23,1 % estimé vs 29,2 % exact, Δ −6,1 pts), car à 2 vb la moyenne
(34,4 ms) dépasse déjà 33,4 ms. Le biais est le **même dans les deux
bras** (même source, même fenêtre) : un effondrement ≥4 vb B vs A reste
détectable, mais un Δ nul ne prouve rien (bruit d'estimation). D'où les
trois issues ci-dessous et l'exigence d'effectifs (§2). Si la session
livre en plus un `frametimeline.csv` horodaté commun, `--source csv`
donne la même estimation ; ne pas forcer `--source gvbs|log` (sortie
vide silencieuse, pas un verdict).

## 2. Procédure exacte (sur copie de la session)

```bash
cp -r fair-session-nopace-hist-0124/ /tmp/nopace-copy/   # session d'origine intacte
python3 /root/Dev/ps3/moteur/scripts/xbox-vb-dist.py /tmp/nopace-copy \
    --window marche --source gap
python3 /root/Dev/ps3/moteur/scripts/xbox-vb-dist.py /tmp/nopace-copy \
    --window marche --source gap --json
# preuves de levée, bras B uniquement :
grep -m1 "nopace: presents=" /tmp/nopace-copy/B1/ps3base.log   # waits=0 exigé
grep -m1 "nopace: presents=" /tmp/nopace-copy/B2/ps3base.log
grep "sessionframes armed" /tmp/nopace-copy/*/ps3base.log      # GFRM1 armé, 4 manches
```

L'outil vit dans `moteur/scripts/` (pas dans le worktree nopace-hist,
qui n'a pas de `scripts/`) : chemin absolu ci-dessus, à adapter si la
copie de session est lue depuis un autre arbre.

Vérifications préalables (sinon issue (c)) : `frames.bin` GFRM1 lisible
dans les 4 manches, `hist_total` ≈ flips de la fenêtre, jambes non
vides. L'outil revérifie les `hist_*` déclarés par recount des gaps et
signale tout écart bucket par bucket.

## 3. Seuils

`xbox-vb-dist.py` rend, par bras poolé, les fractions 2 vb / 3 vb /
≥4 vb / ≥3 vb avec IC95 de Wilson, et le Δ(B−A) Newcombe (95 %, score
hybride) + test z — **sur ≥3 vb seulement** dans son verdict intégré.
Ici **le critère est ≥4 vb** (la session teste les images à ≥4 vb) :
appliquer la même fonction `newcombe_diff(k,n)` de l'outil aux comptes
≥4 vb poolés du JSON (`bras.{A,B}.dist.ge4vb`), p. ex. :

```python
import importlib.util
s = importlib.util.spec_from_file_location("v", "/root/Dev/ps3/moteur/scripts/xbox-vb-dist.py")
m = importlib.util.module_from_spec(s); s.loader.exec_module(m)
d, lo, hi = m.newcombe_diff(kA_ge4, nA, kB_ge4, nB)   # Δ(B−A) en fraction
print("Δ≥4 vb : %.1f pts, IC95 [%.1f ; %.1f]" % (100*d, 100*lo, 100*hi))
```

et exiger, pour conclure :

- **≥4 vb** : IC95 Newcombe de Δ(B−A) **strictement < 0** (borne haute
  < 0) ;
- **≥3 vb** : IC95 Newcombe de Δ(B−A) **strictement < 0** également
  (cohérence : l'effondrement ≥4 vb ne doit pas être un simple
  déplacement vers 3 vb sans gain ≥3 vb) ;
- effectif poolé **n ≥ 100/bras** (garde-fou de l'outil ; à
  n≈1 200/bras, p̂≈0,56, le seuil calculé est ≈ ±4 pts — jamais de
  règle fixe en points).

Si l'un des deux IC95 contient 0 → pas de conclusion « grille cause »
(issue (b) ou (c) selon l'effectif, cf. §4). Sources incomparables
(exact vs estimé) → `indéterminée` de l'outil, issue (c).

## 4. Trois issues possibles

| Issue | Condition | Lecture |
|---|---|---|
| **(a) La grille cause** | IC95 Newcombe Δ≥4 vb < 0 **et** Δ≥3 vb < 0, **et** `nopace: waits=0` confirmé au log B (presents comptés), bras comparables | L'image prête attendait le tick 59,94 Hz ; sans attente elle sort aussitôt. Grille identifiée comme cause des ≥4 vb. |
| **(b) La grille est innocente** | `waits=0` confirmé, presents comptés, mais fractions ≥4 vb (et ≥3 vb) **inchangées** : IC95 Δ contient 0 à effectif suffisant (n ≥ 100/bras, idéalement ≈1 200) | Les stalls ≥4 vb ne viennent pas de la grille (GPU/present, submit, draw long) ; levier disculpé et retiré de la pile. |
| **(c) Données insuffisantes** | `nopace:` absent du log B ou `waits>0` inexpliqué ; `frames.bin` illisible/GFRM1 seul sans gaps ; n < 100/bras ; fenêtre `marche` indéterminée ; sources incomparables | Levée non prouvée ou mesure invalide (build-id ≠ `nopace-hist-0124`, `PS3BASE_NOPACE=0`, session incomplète) ⇒ **aucun verdict mécanisme**, pas un moyenné. |

## 5. Deuxième effet attendu — variance du gap

Sans pacing, le gap moyen peut se déformer sans que les ≥4 vb
disparaissent : les flips partant dès que prêts, les intervalles
deviennent **irréguliers** (image à 1 vb suivie d'un trou), donc
**variance du gap en hausse** B vs A, à moyenne comparable. C'est le
signe que le levier est un **discriminateur et non une solution** :
il supprime l'attente de grille, pas la cause amont.

Mesure associée (même copie, même fenêtre) : variance/écart-type des
`gap` GFRM1 par bras + `grid_us p50/max` du log `nopace:` + buckets
`hist_*` recountés par l'outil. Lecture simple (stdlib, sans run) :

```python
import importlib.util, statistics, struct
s = importlib.util.spec_from_file_location("v", "/root/Dev/ps3/moteur/scripts/xbox-vb-dist.py")
m = importlib.util.module_from_spec(s); s.loader.exec_module(m)
for bras in ("A1", "A2", "B1", "B2"):
    recs, _ = m.parse_frames_bin("/tmp/nopace-copy/%s/frames.bin" % bras)
    gaps = [g for (_t, g, _n) in recs]
    print(bras, "n=%d moy=%.2f ms var=%.2f ecart-type=%.2f" % (
        len(gaps), statistics.mean(gaps), statistics.pvariance(gaps),
        statistics.pstdev(gaps)))
```

Variance B > variance A avec ≥4 vb inchangés = (b) renforcé (grille
innocente, irrégularité ajoutée) ; variance en hausse **avec**
effondrement (a) = mécanisme confirmé mais pacing dégradé — à
rapporter comme tel, jamais comme « gain ».

## 6. Adoption refusée sans captures propres

> **Adoption refusée sans captures propres (tearing / à-coups).**
> Présenter hors grille expose à des intervalles irréguliers : les
> captures t0/t30/t60 des deux bras doivent être comparées à la
> référence avant tout verdict d'adoption (`identique` /
> `acceptable` / `divergent`). Tearing ou à-coups visibles = rejet
> pour adoption, même si l'issue (a) identifie la grille comme cause.
> Le verdict mécanisme (§4) reste lisible sur `frames.bin` + `waits=0` ;
> l'adoption, elle, est refusée tant que les captures propres
> (sans tearing ni à-coups) ne sont pas produites.
