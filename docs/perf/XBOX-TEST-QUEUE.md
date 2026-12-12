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
| V1 | pré-création pipelines/modules au chargement | precreate | **DLL prête** `precreate-1711c` md5 `fad0237d…`, id `precreate-1711c`, préflight OK, rebuild bac+cache neufs (`precreate-uwp-c`/`build-fresh`) ; `1711b` crashée au boot | à tester |
| V1b | pré-création + sonde frames | precreate-probe | build en cours | — |
| V2 | découplage attente vblank du FIFO (`flipdecouple`) + sonde corrigée | flipdecouple-probe | **DLL prête** `flipdecouple-probe-1835` md5 `a146ca2e…` (63 596 032 o) ; variante seule déjà **REJETÉE** : B 19,25 fps vs A 22,81 (−15,6 %), 3,02 vb (100 % à 3) vs 2,60, 516 slowframes — diagnostic histo par image | à retester avec sonde |
| V3 | chunk de submit 400 → 800 (moins de flushs) | chunk800 | build | — |
| V4 | cache de pipelines D3D12 persistant | pipecache | build | — |
| V5 | cache interleave vertices | interleave | **DLL prête** `interleave-1720` md5 `5edcf7f7…` (63 587 840 o, préflight OK, NAS `_candidates/gta/`) ; `IMPORTS_IDENTICAL=False` limité à `libstdc++` (4 symboles), exports identiques | à tester |
| V6 | chunk de submit 400 → 1600 | chunk1600 | **DLL prête** `chunk1600-1811` md5 `4e005b46…` | à tester |
| V7 | threads de décodage 3 → 8 | texthreads | build | — |
| V8 | priorité hôte PPU `ABOVE_NORMAL` | ppuprio | build | — |
| V9 | clear différé, sauté si draw plein écran (`clearless`) | clearless | **DLL prête** `clearless-2011` md5 `8439c557…` (63 580 672 o, préflight OK, NAS `_candidates/gta/`) ; `IMPORTS_IDENTICAL=False` limité à `libstdc++` (4 symboles), exports identiques | à tester |
| V13 | attributs vertex entrelacés en 1 buffer (`vslots2`) | vslots2 | **DLL prête** `vslots2-2156` md5 `aaa60b32…` (63 578 624 o, `.text` 0x39df000, préflight OK, NAS `_candidates/gta/`) ; imports = comptages de `statememo-2023`, exports identiques | à tester |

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
| `interleave-1720` | `5edcf7f7…` | 63 587 840 | cache décodage attributs (vertices) | déposée, en attente |
| `clearless-2011` | `8439c557…` | 63 580 672 | clear différé/sauté si draw plein écran (record ~16,5 ms) | déposée, en attente |
| `vslots2-2156` | `aaa60b32…` | 63 578 624 | attributs vertex entrelacés en 1 buffer (1 `SetVertexBuffer`/draw) | déposée, en attente (cf. VARIANT-VSLOTS2.md) |

Chemin : `//192.168.100.100/xbox-dev/_candidates/gta/<build-id>.dll(.json)`.
Le script de session accepte `smb:_candidates/gta/<build-id>.dll` (copie NAS→jeu en flux).
