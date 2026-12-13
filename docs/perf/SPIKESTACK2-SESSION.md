# SPIKESTACK2-SESSION — plan de session `spikestack2-0157` (préparation, aucun run)

Paquet relu en flux SMB **13/12 (cette préparation)** : `spikestack2-0157.dll`
md5 `79a6d0ef9001af0d72d4828cca865ba4`, **63 623 680 o** — conforme au JSON
NAS (`_candidates/gta/spikestack2-0157.json`, `dir` + `get` en flux).
Chaînes ASCII dans le binaire livré : `pipecache:` ×11, `unifone:` ×1,
`texmemo:` ×1, `stack2:` ×1, `sessionframes` ×2, `GOWA_FRAMES_HIST` ×3,
build-id `spikestack2-0157` ×1 ; kill-switches `PS3BASE_PIPE_CACHE_DISK`
×3, `PS3BASE_UNIF_ONE` ×1, `PS3BASE_TEX_MEMO` ×1. **`finishgate` : 0 hit**,
`PS3BASE_FINISH_GATE` : 0 hit (les seuls `finish` sont `presentprof`/
`imv finish:` de la base — aucun code levier). Pile image-identique depuis
`76ae9448` (= `c36ba73b`) : `pipecache-disk` (`13279135`) + `unifone`
(`8eee2f81`) + `texmemo2` (`aa8d7179`) + hist portable + compteur `stack2:`
(`b5e64425`, branche `perf/spikestack2`, voir `VARIANT-SPIKESTACK2.md`).
Bras A : `frames-hist-2332.md5 fbb1c43f067fded4ce823aa051a0584a`, 63 591 936 o
(JSON NAS relu en flux, conforme).

## Commande de session exacte (A = `frames-hist-2332`, B = cette DLL)

```sh
cd /root/Dev/ps3/xbox-proof && \
A_SRC='smb:_candidates/gta/frames-hist-2332.dll' \
A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 \
B_MD5=79a6d0ef9001af0d72d4828cca865ba4 B_SIZE=63623680 EXPECT_B_ID=spikestack2-0157 \
BUDGET=480 ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
  'smb:_candidates/gta/spikestack2-0157.dll' spikestack2-0157
```

Dry-run **exécuté dans cette préparation** (même commande + `--dry-run`,
avant le tag) : **exit 0**, aucun contact console/SMB, aucun verrou pris.
Plan affiché : ordre BA (2 manches, une session de 480 s), A/B conformes
aux md5 ci-dessus, sonde `frames-hist` (sentinelle `sessionframes` +
`env.txt GOWA_FRAMES_HIST=1` déposés/relus avant lancement), preuve
`sessionframes armed` exigée par manche. Le garde de tour signale
« REFUS tour » au dry-run (dernier détenteur gta, free < 300 s) : c'est
attendu et sans effet en `--dry-run` ; au lancement réel, attendre le
tour (voir §Règle de tour). `--require-aa` **non** requis ici (la bande
de bruit de référence fait office de seuil, voir ci-dessous) ; si une
session 0 A/A valide est présente, ajouter `--require-aa` (avec
`AA_NOISE_FILE`) — le dry-run reste exit 0 dans les deux cas.

## Ce que la session doit montrer

Fenêtre de marche `ly-` +5,2→+62,2 s, Δ = B−A apparié par image
(`frames.bin` GFRM1 des deux bras, sinon session invalide).

- **Δgap moyen < −4,6 ms** (baisse) : seuil de bruit de référence
  `|Δmoy| ≤ 4,6 ms` (`LEDGER.md`, n=4). En dessous de −4,6 ms : hors
  bruit, effet cumulé crédible. Entre −4,6 et 0 : compatible avec le
  bruit, ne rien conclure. Décision usuelle en sus : IC95 excluant 0
  et |Δ| ≥ 1 ms/image (`MECHANISM-VERDICT.md`).
- **spikes/min** (images ≥50 ms/min) : B < A attendu, **secondaire**
  (CV 35–55 % ; `pipecache` seul : +5,5 %/min malgré Δgap confirmé).
- **max / p99.9** (`hist_*` des `frametimeline-summary.txt`) : en baisse,
  garde-fous de non-régression — jamais critères seuls. Solo pipecache :
  max 581→180 ms, p99.9 172→139 ms. `hist_total` par manche = flips de
  la fenêtre, sinon histogramme invalide.
- **Bucket médian** (33,4–50 ms) : ne doit pas gonfler — c'est le signe
  qui a condamné `finishgate` (Δgap +4,06 ms partout, spikes +81 %).
- **Compteurs B** (chaque levier prouve son mécanisme, pas seulement
  le gap) : `stack2: pipecache=1 unifone=1 texmemo2=1` (facteurs
  effectifs relus à la publication 1/900 frontières) ;
  `pipecache: loaded>0` au **2e lancement** (1er lancement froid :
  `missed` croissant attendu, budget `PS3BASE_PIPE_CACHE_BUDGET_MS`
  défaut 20 000 ms), `created` plat dès le menu, `hits` croissant,
  aucun `SLOWCREATE pipeline` en marche ;
  `unifone: reserves` ≈ draws, `directes` = 0 ;
  `texmemo: saved` croissant en scène.
- **Rendu** : image identique attendue (mêmes pipelines/bindings,
  créés plus tôt / liés moins cher) ; captures t0/t30/t60 des deux
  bras. fps **non jugé**.

## Contre-épreuves par kill-switch, sans rebuild

Chaque levier garde **son** kill-switch, relu sans rebuild
(`env.txt` LocalState, même patron que `GOWA_FRAMES_HIST=1` déposé par
le script de session) : `PS3BASE_PIPE_CACHE_DISK=0` (= comportement
pipecache de `76ae9448` exact), `PS3BASE_UNIF_ONE=0`, `PS3BASE_TEX_MEMO=0`.
La ligne `stack2:` doit alors afficher le facteur à 0 et les cumuls du
levier figés (si `PS3BASE_PIPE_CACHE_DISK=0`, `stack2_tick()` continue
de publier avec `pipecache=0` — c'est attendu, voir
`VARIANT-SPIKESTACK2.md`).

**Dans une même session si possible** : le script fair AB ne dépose
qu'un seul `env.txt` par manche ; la voie honnête en **une prise de
verrou** est donc soit (a) BA nominal ci-dessus + **un second boot B
avec un kill-switch à la fois** dans la même session (relance du même
script avec `env.txt` étendu — modification du script = hors scope de
cette préparation, à arbitrer au lancement), soit (b) session Live en
phases (`xbox-live-ab-session.sh --phases off:60,on:60,off:60,on:60`)
si un mécanisme live le permet — or les `-live` de `unifone`/`texmemo2`
sont **absentes du NAS** (`ARTIFACTS-INDEX.md`), donc (b) non disponible
pour ces leviers. Arrêt par levier : Δ ≤ seuil A/A, p99 ↑, compteur nul,
`DEVICE LOST` ⇒ rollback du levier seul (la pile se démonte sans
rebuild). Priorités de surveillance : `texmemo2` (clé incomplète =
texture stale silencieuse), `unifone` (wrap en plein draw = offsets),
`pipecache-disk` (1er lancement sans cache).

## Ce qui invalide la session

Build-id A = B ; `sessionframes armed` absent d'un log de manche ;
`frames.bin`/`frametimeline.csv` manquant d'un bras (hist log-averaged
= preuve interdite) ; `hist_total` ≠ flips de la fenêtre ; fenêtre de
marche divergente >10 % ; `DEVICE LOST`/crash ; restaura
`c36ba73b` non prouvée par md5 en flux (exit 3 = stop, ne pas relancer) ;
`loaded=0` au 2e lancement (mécanisme pipecache non prouvé : la pile
ne vaut alors que `unifone`+`texmemo2`) ; `stack2:` facteurs ≠ 1 en
nominal (kill-switch résiduel ou sonde mal armée).

## Rappel d'objectif — la pile ne suffit pas pour 100 % ≤33,4 ms

`DRAWS-MODEL` : ≈700 draws/image tiennent en 33,4 ms ; l'image médiane
en fait ≈1049 (p99 : 1330). Les leviers coût/draw cumulés ne valent que
≈11,4 ms contre 122–500 ms requis pour tenir 100 % ≤33,4 ms — **sans
retirer des draws**. Le but de cette session est donc de **mesurer
l'effet cumulé** de la pile image-identique sur la queue (Δgap, spikes,
max, p99.9), **pas de déclarer l'objectif atteint**. Toute lecture
« 100 % ≤33,4 ms » serait un contresens : le critère reste le Δgap
hors bruit (>4,6 ms) avec mécanismes prouvés levier par levier.

## Règle de tour (rappel)

Cycle **GTA → LEGO → forge**, ≤10 min chacune (ici budget 480 s,
2 manches BA dans une prise de verrou), verrou rendu (`free` dans
`console.lock`, append-only) entre les deux — jamais deux sessions du
même côté de suite, jamais voler le tour de l'autre. Le script prend
le verrou (`flock -n` fd 9) seulement au lancement réel ; `--dry-run`
ne prend rien. Priorité 3 LEGO > forge > GTA ; avant prise :
`free…(gta…)` confirmé et restauration `c36ba73b` prouvée (sinon stop).
Transferts en flux SMB uniquement (`smbclient get … /dev/stdout`),
aucun serveur HTTP sur noext, rien >50 Mo dans `/tmp`.
