# État de l'objectif — 30 fps verrouillés

**Objectif** : 100 % des images ≤33,4 ms, 0 image ≥50 ms,
marche 60 s + conduite 60 s, 2 sessions (`OBJECTIVE-EVIDENCE.md:3`).
Référence `c36ba73b` : ~23–24 fps, 39,78 ms/img médianes
(`REPORT-DAY.md:14`), ~4 % de ≥50 ms en session saine
(1,88–2,20 % en A/A, `TRIAGE.md:12`), jusqu'à 15–27 % en session
dégradée (réf. 2,2–12,5 % entre sessions, `TRIAGE.md:5-6`).

**Prouvé** : rien sur le fps — aucun levier au-delà du bruit
(`REPORT-DAY.md:15`). `pollless` réduit les ≥50 ms d'environ
1,6–1,9× à code identique (2,17 % vs 3,40–4,09 %), non confirmé
en ABBA ; la paire appariée était invalide (draws/flip −14,2 %,
`TRIAGE.md:12`).

**Mesuré mais piégeux** : biais d'ordre/compilation +7,1 %
(fps +15 % observé − ~9 % de biais ≈ +6 %, `TRIAGE.md:12`) ;
référence variant de 4,1 à 26,8 % de ≥50 ms entre sessions ;
histogramme actuel inutilisable (compteurs par blocs de 60
flips) ; `%≤33,4` et `p99` non mesurables avant la sonde
`frames-hist`.

**Pour conclure** : ABBA 16 min même session, critères par
image (`OBJECTIVE-EVIDENCE.md:21`), ~2× de réduction des
≥50 ms, confirmation sur 2 sessions, restauration md5 prouvée.
Chantiers : `frames-hist` (histogramme par image) ; `timers`
(détail CPU par poste) ; `gpustamp` (temps GPU) ;
`finishgate`/`fifospin` (attente `Finish`/FIFO).

**Risque principal** : la cible −6,4 ms sur la médiane
(`REPORT-DAY.md:15`) n'est couverte par aucun levier seul —
meilleure borne individuelle ~2 ms (`TRIAGE.md:13`). Il faudra
cumuler, donc prouver l'additivité par pile.
