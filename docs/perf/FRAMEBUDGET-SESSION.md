# FRAMEBUDGET-SESSION — deux bras BA ≤10 min, `--probe frames-hist` (préparation, aucun run)

`SLOW-FRAME-SIGNATURE.md` (`fe025be7`) : à `draws` fixés, `gap−draw`
prend +11…+21 ms sur les lentes, `draw` n'explique que +1…+5 ms → la
cause est dans `wait`/`submit`, que seule la sonde `framebudget` mesure.
Cette page prépare la session qui tranche, par image, draw vs wait vs
submit. **Aucun run effectué pour la préparer** ; commande prouvée par
dry-run accepté (voir §5).

## 1. Artefacts vérifiés sur le NAS (`_candidates/gta/`, flus SMB)

| artefact | md5 (relu en flux) | taille | source du md5 |
|---|---|---|---|
| `framebudget-0014.dll` (B, sonde) | `3f1aaa07d1573496eae1a34c2c133093` | 64 438 272 o | JSON `_candidates/gta/framebudget-0014.json` + relecture flux conforme |
| `frames-hist-2155.dll` (A, référence+sonde) | `95c30d24be91d190ac6776d48f3ab249` | 63 591 936 o | JSON `frames-hist-2155.json` + relecture flux conforme |
| restauration `c36ba73b` (locale, toujours) | `c36ba73beeb2ce327c031a3249c4a6ff` | 69 076 418 o | `REF_MD5`/`REF_SIZE` figés du script ; fichier local relu conforme |

Chaînes binaires relues sur `framebudget-0014.dll` (flux, jamais en
copie durable >50 Mo sur noext) :

- `framebudget: f=%llu draws=%llu draw_ms=%.3f top1_ms=%.3f top5_ms=%.3f submit_ms=%.3f wait_ms=%.3f vb=%llu total_ms=%.3f` — les 7 champs annoncés (`draw_ms`, `top1_ms`, `top5_ms`, `submit_ms`, `wait_ms`, `vb`, `total_ms`) + `f`/`draws` ;
- `framebudget-win:` présent.

JSON `framebudget-0014.json` (`fields_to_extract`) : ligne par frame
`framebudget:` `f/draws/draw_ms/top1_ms/top5_ms/submit_ms/wait_ms/vb/total_ms`,
résumé `framebudget-win:` (fenêtre 60 frames : `over265/over334/over50`
+ parts `draw/wait/submit` moyennes sur les frames >26,5 ms), contrôles
`draw+submit+wait==total`, `top1≤top5≤draw` ; kill-switch
`PS3BASE_FRAMEBUDGET=0`. Base `76ae9448` (= `c36ba73b`), branche
`perf/framebudget`, commit `ce2ed447` — mesure seule, aucun levier.

## 2. `--probe frames-hist` dans `xbox-fair-ab-session.sh`

Oui, le script sait lancer une session sonde et récupérer `frames.bin` :

- option `--probe frames-hist` (ou `PROBE=frames-hist`), lue en tête de
  script ; toute autre valeur = refus exit 2 ;
- pré-contrôle binaire de la DLL **déployée** (strings ASCII + UTF‑16LE) :
  accepte si au moins un mécanisme d'armement est présent — sentinelle
  `sessionframes` **ou** `GOWA_FRAMES_HIST`/`env.txt` ; refus seulement
  si **aucun** des deux (armement impossible) ;
- `--probe` **exige** l'override du bras A (`A_SRC`+`A_MD5`+`EXPECT_A_ID`) :
  sans override, A = `c36ba73b` sans sonde ⇒ refus exit 2 avant tout
  contact (le p99 A-vs-B n'existerait pas) ; `--aa` incompatible ;
- par manche (avant l'arrêt) : dépose et relit sentinelle
  `LocalState\sessionframes` (vide) + `env.txt` `GOWA_FRAMES_HIST=1`,
  récupère depuis `LocalState\session` : `frametimeline.csv`,
  `frames.bin`, `frametimeline-summary.txt` + `ps3base.log` de session ;
- preuve exigée par manche : `sessionframes armed` dans
  `LocalState\session\ps3base.log`, sinon manche refusée (`die`) — un
  build armé par sentinelle seule (ex. `frames-hist-2155`) est annoncé
  « probe: armement par sentinelle seule », jamais présenté comme
  variable active ;
- histogramme `log-averaged` interdit comme preuve : `frames.bin`
  absent ou `hist_source=log-averaged` ⇒ manche invalide (code 4).

## 3. Conception retenue — et sa limite (à lire avant tout run)

**Choix proposé : deux bras, ordre `BA`, ≤10 min.**

```text
A = frames-hist-2155   (c36ba73b + sonde frames.bin)
B = framebudget-0014   (c36ba73b + sonde framebudget)
--order BA             (B d'abord, comme le témoin A/A)
BUDGET=480 (défaut BA : 2 manches, une session)
```

Pourquoi deux bras plutôt qu'un bras unique :

- l'analyse décisive est **appariée** (`xbox-paired-slowframes.py`) :
  images lentes appariées sur `total_ms` ±5 ms, puis Δ par poste
  (`draw_ms`/`wait_ms`/`submit_ms`/`top1_ms`) dans la même image. Sans
  bras A de référence mesuré dans la même session, Δ n'existe pas et il
  ne reste que des parts internes au bras B — suggestives, non probantes ;
- `--probe` impose de toute façon les **deux** bras armés (refus exit 2
  sans override A) : un bras unique `--probe` est impossible par
  construction du script ; sans `--probe`, le bras A `c36ba73b` n'a ni
  `frames.bin` ni `framebudget` → aucune jointure possible ;
- `BA` (B d'abord) : la sonde `framebudget` est l'objet de la session ;
  si la manche B casse (timeout, crash), la donnée critique est déjà
  récupérée ; l'ordre est le même que celui du témoin A/A documenté.

**Limite connue, vérifiée par chaînes binaires (à ne pas rater)** :
`framebudget-0014.dll` ne porte **aucune** des deux sentinelles que
`--probe` dépose — `sessionframes` : 0 hit (ASCII et UTF‑16LE),
`GOWA_FRAMES_HIST`/`env.txt` : 0 hit. Seule `framebudget:`/`framebudget-win:`
y sont présentes. Conséquence probable : la manche B échouera à la
preuve `sessionframes armed` (« sonde non armée, manche refusée ») et
`frames.bin` restera absent côté B — le script **refuse
préalablement** un build local sans aucun mécanisme, mais pour une
source `smb:` le contrôle binaire local est impossible et la preuve est
différée à la manche ; le dry-run l'annonce explicitement (« source B
smb : mécanismes sonde non vérifiables localement »).

C'est exactement le point à trancher **avant** le run : soit sceller un
artefact combiné `framebudget` + sonde `sessionframes` (nouveau build-id,
nouveau JSON — hors périmètre de cette préparation), soit lancer le bras
unique sans `--probe` (voir §4, variante) et accepter une lecture
intra-bras. Ne pas lancer la commande §4 en espérant que `--probe`
« marche quand même » : les chaînes ne sont pas là.

La commande ci-dessous est donc **prête et acceptée au dry-run**, mais
son exécution réelle doit attendre la décision combinée/séparée.

## 4. Commande exacte

Variables scellées (md5 complets relus en flux, tailles du partage) :

```bash
cd /root/Dev/ps3/moteur/ps3base2
A_SRC=smb:_candidates/gta/frames-hist-2155.dll \
A_MD5=95c30d24be91d190ac6776d48f3ab249 \
A_SIZE=63591936 \
EXPECT_A_ID=frames-hist-2155 \
B_MD5=3f1aaa07d1573496eae1a34c2c133093 \
B_SIZE=64438272 \
EXPECT_B_ID=framebudget-0014 \
scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
  smb:_candidates/gta/framebudget-0014.dll framebudget-probe
```

- `EXPECT_A_ID=frames-hist-2155`, `EXPECT_B_ID=framebudget-0014` : build-id
  vérifiés par manche ; build-id identiques ⇒ refus du verdict ;
- `--probe frames-hist` : sentinelle + `env.txt` déposés/relus par manche,
  `frametimeline.csv`/`frames.bin`/`frametimeline-summary.txt` récupérés
  depuis `LocalState\session`, preuve `sessionframes armed` exigée ;
- `--order BA`, `BUDGET=480` (défaut BA : 2 manches, une session) ;
  sortie ` /root/Dev/ps3/xbox-proof/fair-session-framebudget-probe/{B,A}/`
  (manches `/B` puis `/A` en BA) ;
- durée estimée : **≤480 s** (budget script) ; manche-type mesurée
  ~190 s (démarrage + nav 120 s + fenêtre 60 s + extraction) ⇒ deux
  manches ≈ 380–480 s, dans le plafond ≤16 min du runbook.

**Variante bras unique** (si l'on choisit de ne pas combiner les sondes —
acceptée aussi au dry-run, exit 0, mais sans `frames.bin` ni Δ apparié) :

```bash
B_MD5=3f1aaa07d1573496eae1a34c2c133093 B_SIZE=64438272 \
EXPECT_B_ID=framebudget-0014 \
scripts/xbox-fair-ab-session.sh --order BA \
  smb:_candidates/gta/framebudget-0014.dll framebudget-probe
```

Lecture alors : parts intra-bras sur les frames >26,5 ms
(`framebudget-win:`) + contrôle `draw+submit+wait==total` — ne tranche
pas le Δ A-vs-B.

## 5. Dry-run (sans contact) — preuve d'acceptation

Commande de la §4 avec `--dry-run` ajouté, **aucun contact console/SMB,
aucun verrou pris**, exit 0 :

```text
DRY-RUN precreate A/B — aucun contact console/SMB, aucun verrou pris
  ordre des manches : BA (2 manches, UNE session de 480s)
  A (override) : smb:_candidates/gta/frames-hist-2155.dll md5=95c30d24be91d190ac6776d48f3ab249 size=63591936 build-id attendu 'frames-hist-2155'
  B : smb:_candidates/gta/framebudget-0014.dll md5=3f1aaa07d1573496eae1a34c2c133093 size=64438272 build-id attendu framebudget-0014
  SONDE frames-hist (--probe frames-hist) : sentinelle LocalState\sessionframes (vide) + env.txt GOWA_FRAMES_HIST=1 déposés et relus AVANT lancement ; preuve exigée en fin de manche : 'sessionframes armed' ; récupérés : frametimeline.csv, frames.bin, frametimeline-summary.txt ; hist_source=log-averaged(INTERDIT) ⇒ manche invalide (code 4)
  source B smb : mécanismes sonde non vérifiables localement — preuve exigée : 'sessionframes armed' dans LocalState\session\ps3base.log ; bras A smb : idem
EXIT=0
```

Avertissement de tour imprimé dès le dry-run (non bloquant en dry-run,
bloquant au run tant que la console n'est pas rendue) :
`tour dry-run owner=gta dernier_detenteur=forge verdict=REFUS motif=console non rendue (dernière ligne non-free)`.
Le test unitaire du script (`scripts/test_xbox_fair_ab_a_override.sh`,
33 cas) passe, dont les cas `--probe` (stubs sentinelle seule / variable
seule acceptés, DLL sans mécanisme refusée, `--probe` bidon refusé
exit 2, inertie sans `--probe`).

## 6. Ce qu'on lit — et l'analyse ensuite

**Lire, par frame, dans le log de manche** (`ps3base.log` du bras B) :

```text
framebudget: f=<n> draws=<n> draw_ms=<ms> top1_ms=<ms> top5_ms=<ms> submit_ms=<ms> wait_ms=<ms> vb=<ticks> total_ms=<ms>
framebudget-win: frames=60 over265=<n> over334=<n> over50=<n> over265_part draw=<pct>% wait=<pct>% submit=<pct>%
```

Contrôles de cohérence avant toute conclusion :
`draw_ms+submit_ms+wait_ms == total_ms` (à la précision d'affichage),
`top1_ms ≤ top5_ms ≤ draw_ms`, lignes présentes sur la fenêtre `ly-`.

**Analyse** (`xbox-paired-slowframes.py`, fenêtre `ly-` +5,2→+62,2 s,
lente = `total_ms` > 50 ms, appariement |Δ`total_ms`| ≤ 5 ms,
`draws` ±10 %) :

```bash
python3 /root/Dev/ps3/moteur/scripts/xbox-paired-slowframes.py \
  /root/Dev/ps3/xbox-proof/fair-session-framebudget-probe/A \
  /root/Dev/ps3/xbox-proof/fair-session-framebudget-probe/B
```

Δ = B−A par poste (`draw_ms`, `wait_ms`, `submit_ms`, `top1_ms`, `vb`,
plus `gap`, `total_ms`, `draws`, résidu `gap−draw`) avec IC95 bootstrap ;
significatif = IC95 exclut 0 et |Δ| ≥ 1 ms ; dominant si |Δ| ≥ 1,5× le
second, sinon « mixte » ; < `--min-pairs` (défaut 3) paires ⇒ non concluant.
Jointure `framebudget`↔image : par indice si les comptes en fenêtre sont
égaux, sinon plus proche timestamp (±100 ms par défaut) ; `framebudget`
trop sparse (<80 % des images) ⇒ ignoré, signalé. Sans `framebudget`
des deux côtés : repli `gap`/`draw` seul, mention explicite que `wait`
ne peut pas être attribué. Juger le levier sur la part appariée
(`wait` dominant = attente ; `draw_ms`/`top1` = charge), jamais sur
`spike/min` ni `fps`.

## 7. Ce qui invalide la session

- **sonde non armée** : `sessionframes armed` absent de
  `LocalState\session\ps3base.log` ⇒ manche refusée par le script
  (« sonde non armée ») ; `frames.bin` absent ou
  `hist_source=log-averaged` ⇒ verdict refusé (code 4). **C'est le cas
  attendu aujourd'hui côté B** (`framebudget-0014` sans sentinelle —
  §3) : ne pas conclure, resceller un combiné ou basculer en variante
  bras unique ;
- **`draws`/flip divergent > 12 %** entre bras (règle du verdict
  mécanismes) : manche exclue du pool — les Δ par poste ne sont plus
  comparables à charge égale ;
- **`DEVICE LOST` / crash** en manche : session invalide, restauration
  `c36ba73b` exigée avant tout relancement ;
- fenêtre effective divergente >10 %, build-id manche ≠ attendu,
  `framebudget:`/`framebudget-win:` absents, `draw+submit+wait ≠ total` :
  session invalide (codes 2/3/4 du script selon le stade).

## 8. Garde-fous (rappel — le script les impose, ne pas les contourner)

- **verrou append-only** : `/root/Dev/ps3/console.lock` pris en
  `flock -n` par le script ; journal `/root/Dev/ps3/console-events.log`
  en append (`>>`) — jamais de réécriture ;
- **restauration `c36ba73b` toujours** : référence locale
  `dll-gta-ref-c36ba73b.dll` (md5 `c36ba73beeb2ce327c031a3249c4a6ff`,
  69 076 418 o) restaurée après chaque manche + trap EXIT, prouvée par
  relecture md5 en flux ; exit 3 = restauration **non prouvée** ⇒ stop,
  restauration manuelle (voir en-tête du script), ne pas relancer ;
- **ligne `free (gta …)`** : la console doit être rendue — dernière
  ligne du journal de tour en `free … (gta …)` avant prise (garde
  `xbox-turn-guard.sh`, alternance gta/lego/forge) ; au 2026-12-13
  01:05 le dernier détenteur est `forge`, ligne non-`free` : prise
  refusée tant que `forge` n'a pas rendu la console ;
- **≤16 min** : budget session du script (BA = 480 s ; ABBA = 960 s) —
  ne pas dépasser ; une session, un verrou ;
- flux seuls : md5 relu en flux avant/après chaque manche, rien
  >50 Mo sur noext, aucun `http.server` ; transferts par
  `smbclient`/share uniquement.

Préparation seule : aucun run, aucune console contactée, aucun verrou
pris (dry-run uniquement).
