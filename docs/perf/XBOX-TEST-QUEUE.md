# File de tests Xbox — variantes de DLL

Règle : une variante = **un seul** changement par rapport à `c36ba73b` (`76ae9448`).
Chaque sous-agent patche, build dans son bac Harbor, vérifie (md5, taille,
build-id, `diff --stat` sans `lv2/` sauf but explicite), livre un paquet de
test (lien signé, md5, build-id, ce qui change, ce qu'on doit voir).
Rien sur noext. Session 5–8 min, marche + conduite, sonde `frames.bin`,
restauration `c36ba73b` prouvée, verdict automatique.

## Référence (une fois)

| # | variante | sous-agent | état | verdict |
|---|---|---|---|---|
| V0 | `c36ba73b` + sonde `frames` (SLOW=0, CSV flushé) | sessionframes (correction) | build en cours | — |

## File

| # | variante (un changement) | sous-agent | état | verdict |
|---|---|---|---|---|
| V1 | pré-création pipelines/modules au chargement | precreate | **DLL prête** `precreate-1711d` md5 `e1e2d768…`, 63 588 864 o, `.text 0x39e1180`, mingw **posix**, arbre vierge `76ae9448`+patch seul, préflight **OK**, NAS `_candidates/gta/precreate-1711d.dll(.json)` ; `1711b`/`1711c` (win32) crashées au boot | à tester (smoke) |
| V1b | pré-création + sonde frames | precreate-probe | build en cours | — |
| V2 | découplage attente vblank du FIFO (`flipdecouple`) + sonde corrigée | flipdecouple-probe | **DLL prête** `flipdecouple-probe-1835` md5 `a146ca2e…` (63 596 032 o) ; variante seule déjà **REJETÉE** : B 19,25 fps vs A 22,81 (−15,6 %), 3,02 vb (100 % à 3) vs 2,60, 516 slowframes — diagnostic histo par image | à retester avec sonde |
| V3 | chunk de submit 400 → 800 (moins de flushs) | chunk800 | **DLL prête** `chunk800-1807` md5 `1ca387d1…` (63 578 624 o, NAS `_candidates/gta/`) | à tester |
| V4 | cache de pipelines D3D12 persistant | pipecache | build | — |
| V5 | cache interleave vertices | interleave | build | — |
| V6 | chunk de submit 400 → 1600 | chunk1600 | **DLL prête** `chunk1600-1811` md5 `4e005b46…` | à tester |
| V7 | threads de décodage 3 → 8 | texthreads | build | — |
| V8 | priorité hôte PPU `ABOVE_NORMAL` | ppuprio | build | — |
| V8b | priorité hôte `ABOVE_NORMAL` ciblée `MainThread`/`RenderQueue` seuls (autres threads PPU/audio `NORMAL`) ; kill-switch `PS3BASE_GUEST_PRIO=0`, sentinelle `guestprio_off` | guestprio | **DLL prête (posix)** `guestprio-2220` md5 `4e0140d6…` (63 579 136 o, `.text 0x39df000`, mingw 14-posix, préflight OK, NAS `_candidates/gta/`) ; branche `perf/guestprio` `6eaa7668` depuis `76ae9448` (cf. VARIANT-GUESTPRIO.md) | à tester |

## Dépôt des candidates (NAS, pas noext)

Les DLL candidates vivent sur le NAS : `_candidates/gta/<build-id>.dll` +
`<build-id>.json` (md5, taille, build-id, commit, sous-agent, ce qui change,
ce qu'on doit voir, sortie préflight). Dépôt par le sous-agent :
`curl -fsL <lien signé> | smbclient -A /root/.config/xbox-smb-rw.auth //192.168.100.100/xbox-dev -D _candidates/gta -c "put /dev/stdin <build-id>.dll"`,
puis md5 relu en flux. Session : la DLL passe de `_candidates/gta/` à
`gta-unif/` en flux (`get stdout | put stdin`), md5 relu, référence restaurée.
Plus aucune DLL candidate sur noext.

## Préflight obligatoire (avant TOUTE session)

Une DLL n'entre dans la file que si le sous-agent qui la livre fournit :
1. build depuis un **dossier neuf** (`rm -rf build`, aucun cache partagé) ;
2. **build-id lu dans la DLL** = id annoncé ;
3. `/root/Dev/ps3/dll-preflight.py <dll>` → **VERDICT: OK** (colle la sortie) ;
4. **imports/exports diffés vs `dll-gta-ref-c36ba73b.dll`** : identiques hors build-id ;
5. `uwp_entry`, `bin/gta/EBOOT.elf`, `BLES02219` présents ;
6. taille/sections comparées à un build qui tourne (`flipdecouple-1656`, 63 582 720 o).

## Protocole de session (≤10 min, autorisation permanente)

1. verrou `console.lock` ; refus Grove étranger ;
2. déploiement DLL par flux (md5 relu), sentinelle `sessionframes` ;
3. monde (`draws>1M`, `flips>2000`) ; marche 60 s + conduite 60 s ;
4. récupération `session/frames.bin` + log + captures t0/t30/t60/t90/t120 ;
5. suppression sentinelle, restauration `c36ba73b` (md5 relu), verrou rendu ;
6. verdict <2 min : histogramme ≤33,4 / 33,4–50 / ≥50, p50/p99, draw, spikes
   classés (shader / draw / attente), `SLOWCREATE`, `pipelines created`.

## Résultats connus (référence)

- c36ba73b, marche 94–151 s : 2,8 % ≥50 ms, draw 22,0 ms, frame méd. 39,8 ms.
- Sonde 17:56 (biaisée par 1 183 logs `slowframe`) : marche 2,4 % ≤33,4,
  72,5 % 33,4–50, 25,1 % ≥50 ; draw méd. 27,2 ; conduite 5,7 / 91,6 / 2,7.
- Les gros spikes sont corrélés à `CreateRenderPipeline` (~139 ms, max 741)
  et aux 81 créations en rafale ; `record` = 15,5 ms/image.

## Incidents (12/12 soir)

- **V1 `precreate-1711b` et V6 `chunk1600-1811` crashent au boot sur Xbox** :
  log de session 48–52 octets, une seule ligne `build: id …`, arrêt à 0,1 s,
  aucune ligne settings/draw. Les deux sortent du bac `precreate-uwp`
  (cache CMake contaminé, build-id étranger déjà vu). `flipdecouple-1656`,
  construit dans `unif-uwp-xl`, tourne normalement.
- Conséquence : **rebuilds en bac/cache neufs** exigés pour V1, V6, V10
  (vtxcache2, même bac, suspect). La console n'a pas été laissée dans un
  mauvais état : restauration `c36ba73b` prouvée après chaque essai.
- V2 `flipdecouple` reste **rejetée** (fps −15,6 %, 3,02 vb).

## Candidates sur le NAS (12/12 19:00+)

| build-id | md5 | taille | levier | état |
|---|---|---|---|---|
| `e458dfb0-2026-12-12` | `64877ba5…` | 64 480 768 | priorité PPU ABOVE_NORMAL | déposée, en attente |
| `asyncpipe-1837` | `28d1a0b6…` | 64 486 400 | pipelines asynchrones | **en session** |
| `texthreads-1811` | `fdb55195…` | 63 621 120 | 8 threads de décodage | déposée, en attente |

Chemin : `//192.168.100.100/xbox-dev/_candidates/gta/<build-id>.dll(.json)`.
Le script de session accepte `smb:_candidates/gta/<build-id>.dll` (copie NAS→jeu en flux).

## File posix prête (12/12 20:25)

| build-id | md5 | taille | levier | statut |
|---|---|---|---|---|
| `witness-1950` | `078a9bb5…` | 63 578 112 | témoin c36ba73b sans patch | smoke 3 min en file |
| `chunk800-1807` | `1ca387d1…` | 63 578 624 | chunk 800 | prête |
| `interleave-1720` | `5edcf7f7…` | 63 587 840 | cache interleave | prête |
| `texthreads-1919` | `c4aa47fc…` | 63 579 136 | 8 threads décodage | prête |
| `vtxoffload-1916` | `17e72927…` | 63 583 232 | décodage vertex déporté | prête |
| `fifoaffinity-1918` | `e1b2c015…` | 63 580 160 | affinité FIFO | prête |
| `vtxcache2-1839` | `57268e84…` | 64 439 808 | cache vertex | testé, **neutre** apparié |
| `chunk0-2050` | `a7711871…` | 63 578 624 | chunk 0 (1 submit/trame) | prête (courbe 0/400/800, cf. VARIANT-CHUNK0.md) |
| `statememo-2023` | `bec0359f…` | 63 579 648 | mémo d'état wgpu par draw (bind group + VB/IB) | prête (cf. VARIANT-STATEMEMO.md) |
| `procprio-2117` | `0d3dcac1…` | 63 579 136 | classe processus `ABOVE_NORMAL` au démarrage (`SetPriorityClass`, kill-switch `PS3BASE_PROC_PRIO=0`, sentinelle `procprio_off`) | prête (cf. VARIANT-PROCPRIO.md) |
| `guestprio-2220` | `4e0140d6…` | 63 579 136 | `ABOVE_NORMAL` ciblé `MainThread`/`RenderQueue` seuls, autres threads PPU/audio `NORMAL` (kill-switch `PS3BASE_GUEST_PRIO=0`, sentinelle `guestprio_off`) ; à distinguer de `ppuprio-posix-2041` (tous les threads PPU) et de `procprio-2117` (classe processus) | prête (cf. VARIANT-GUESTPRIO.md) |

## Ordre d'exécution (12/12 — voir QUEUE-ORDER.md)

Rationale : médiane réf 39,8 ms, draw 22,0 (`record` 15,5), 2,8 % ≥50 ms ;
objectif −6,4 ms + 0 ≥50 ms. `chunk800` **rejeté** (record ↓, 3 vb 13 %→57 %,
cf. CHUNK800-REJECT.md) : ligne V3 ci-dessus périmée, ne pas retester.

1. `precreate-probe-2021` (md5 `3395c736…`) — pics ≥100 ms corrélés `shader dumped` ; si plan non persisté → `asyncpipe-1931` à sa place.
2. `statememo-2023` (md5 `bec0359f…`, préflight OK, NAS `_candidates/gta/`) — `record` (bind group + VB/IB) ; tranche le poste médiane.
3. `pollless-1927` — polls de création supprimés, risque faible.
4. `putspin` — latence de réveil FIFO (compteurs hits décisifs).
5. `interleave-1720` — `vertices` 1,77 ms, cache décodage.
6. `fifoaffinity-1918` — trous attente si famine confirmée.

Non testés : `chunk0` (courbe 0/400/800 déjà tranchée, gain prédit négatif),
`texthreads-1919` (réfuté, TEXTURE-DECODE-WAIT), `vtxoffload-1916` (doublon
`interleave`), `ppuprio-posix` / `texbatch` (gain ≤1 ms non décisif).
