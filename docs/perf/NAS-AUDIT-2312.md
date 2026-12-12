# NAS-AUDIT-2312 — `_candidates/gta/` (flux `smbclient`, aucun run)

12/12 soir, lecture seule `get /dev/stdout` / `-Tc - | tar -xOf - | md5sum`,
aucune DLL copiée sur noext. Inventaire final : **48 DLL, 47 JSON** (seul
`vtxcache2-1839` sans JSON, déjà jugé). Échantillon flux re-md5 + ancre exacte
(`extract_build_id` adjacente à `unversioned`/`id %s`) : les 11 dépôts du soir
ci-dessous, tous conformes. `md5 court` = 8 hex du JSON = md5 flux relu.

| build-id | taille (o) | md5 (8) | préflight JSON | sentinelle | statut |
|---|---|---|---|---|---|
| constmemo-2228 | 63581184 | f315dd43 ✔flux | OK gta (12 DLL, K77, ancre lue) | — | lançable |
| bindmemo-2142 | 63580160 | faf1af27 ✔flux | OK gta (delta 0, K77) | — | lançable |
| pipememo-2128 | 63579648 | ed57b31b ✔flux | OK gta (texte complet) | — | lançable |
| finishgate-2242 | 63580160 | 214ede3f ✔flux | OK gta rc=0 | — | lançable |
| timers-2205 | 63588352 | 5b9533f0 ✔flux | OK gta (texte complet) | — | lançable |
| frames-hist-2155 | 63591936 | 95c30d24 ✔flux | OK gta rc=0 | sessionframes (sonde) | sonde, lançable mesure |
| fifospin-2304 | 63580160 | f3d51dbf ✔flux | **absent du JSON** (imports_vs_c36 détaillés, ancre lue en flux) | — | ⚠ préflight à rejouer |
| gpustamp-2212 | 63592960 | 6c728c38 ✔flux | OK gta | sessionframes (sonde) | sonde, lançable mesure |
| vblanksync-2316 | 68626474 | 22b220cd ✔flux | OK* queue COFF (delta 4 174 890) | sessionframes (sonde GVBS1) | sonde, lançable mesure* |
| guestprio-2220 | 63579136 | 4e0140d6 ✔flux | OK gta (+`-preflight.txt`) | `guestprio_off` ✔ présente + `live:` absente | lançable (kill-switch, pas *-live) |
| unifone-2206 | 63579136 | 7fef010b ✔flux | OK gta | — (pas de *-live) | lançable |
| pollless-2120 | 63578624 | 530358f9 (JSON=dir) | OK gta (texte complet) | — | lançable (S2, déjà au plan) |
| submitbatch2-2126 | 63579648 | 8784aeb0 (JSON=dir) | OK gta | — | lançable (déjà au plan) |
| frames-timeline-2050 | 63591936 | a30f2e6c (JSON=dir) | OK gta (texte complet) | sessionframes (sonde) | sonde T (déjà au plan) |

Hors échantillon flux (JSON lus, taille JSON = taille NAS pour les 47) :
tous les anciens au plan/statut inchangés (`NAS-AUDIT.md`). À écarter,
inchangé : win32 `e458dfb0-2026-12-12`, `texthreads-1811` ; doublons
`asyncpipe-1931`/`-posix-2043` (garder `async-20261212`), `ppuprio-posix-2041`
(garder `ppuprio-20261212`), `pollless-1927`/`-probe-2009` (garder `pollless-2120`),
`vtxoffload-1916`/`interleave-1720`, famille `chunk*` jugée, `precreate-*`,
`sublock-2140` reportée. Aucun 0 o, aucun tronqué (48/48 ≥ 63,5 Mo) ;
tailles hors bande 63,5–63,6 Mo = sondes/anciennes non strippées
(`pollless-1927/probe`, `pollonce-2110`, `vblanksync-2316`), pas des échecs.

**`-live` : zéro fichier** (`ls *live*` → `NO_SUCH_FILE`, revérifié en fin
d'audit). Donc `vblanksync-*` est livré sans suffixe `-live` (sonde
`sessionframes`, pas le protocole `xbox-live-ab-session.sh`) et
`putspin-live-*`, `texmemo2-live-*`, `ringbatch-live-*`, `pollless-live-*`,
`unifone-live-*` sont **absents du NAS** — ne pas les lancer en Live A/B.
Chaînes `*_off`/`live:` absentes des 11 binaires flashés (hors `guestprio_off`
présente), cohérent : ce sont des leviers fair A/B classiques, pas des *-live.

**Doublons (même commit + même levier)** : aucun parmi les dépôts du soir
(commits distincts) ; persistent seulement les anciens listés ci-dessus.
Overlap fonctionnel à ne pas empiler : `constmemo`/`bindmemo`/`pipememo`/
`statememo-2023`/`texmemo2-2134` (mémos record), `fifospin-2304` vs
`putspin-2015` (attente flip/put).

## 5 candidates les plus sûres cette nuit

Après session 0 A/A (`witness-1950`) et `--dry-run`, gabarit `EXEC-PLAN.md`
(`--require-aa --order ABBA`, `B_MD5`/`B_SIZE` ci-dessus) :

1. `constmemo-2228` — levier record borné, kill-switch `PS3BASE_CONST_MEMO=0`.
2. `bindmemo-2142` — même famille, préflight complet, delta PE 0.
3. `pipememo-2128` — préflight texte intégral au JSON, ancre lue.
4. `finishgate-2242` — préflight rc=0, 12 DLL = témoin.
5. `guestprio-2220` — sentinelle `guestprio_off` prouvée présente en flux,
   kill-switch sans rebuild ; surveiller l'audio.

En réserve mesure : `frames-hist-2155` puis `gpustamp-2212` (sondes
`sessionframes`, correction histo / champ GPU). `fifospin-2304` seulement
après rejeu `dll-preflight.py --profile gta` (champ absent du JSON).
`timers-2205` : préflight OK mais levier non prioritaire cette nuit.
