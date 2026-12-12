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
| `chunkbudget-2056` | `ed7c509e…` | 63 578 624 | flush chunk adaptatif a budget temps (`PS3BASE_CHUNK_US`, def. 8000 us, plafond draws 400 ; 0=ref exacte) | prête (cf. VARIANT-CHUNKBUDGET.md) |
| `texmemo2-2134` | `a0e5b18b…` | 63 581 184 | mémo de bind textures par unité (`PS3BASE_TEX_MEMO=0` = retour exact) | prête (cf. VARIANT-TEXMEMO2.md) |
| `bindmemo-2142` | `faf1af27…` | 63 580 160 | mémo du dernier SetBindGroup par passe (`PS3BASE_BIND_MEMO=0` = retour exact) | prête (cf. VARIANT-BINDMEMO.md) |

## Ordre d'exécution (12/12 — voir QUEUE-ORDER.md)

Rationale : médiane réf 39,8 ms, draw 22,0 (`record` 15,5), 2,8 % ≥50 ms ;
objectif −6,4 ms + 0 ≥50 ms. `chunk800` **rejeté** (record ↓, 3 vb 13 %→57 %,
cf. CHUNK800-REJECT.md) : ligne V3 ci-dessus périmée, ne pas retester.

1. `precreate-probe-2021` (md5 `3395c736…`) — pics ≥100 ms corrélés `shader dumped` ; si plan non persisté → `asyncpipe-1931` à sa place.
2. `statememo-2023` — `record` (bind group + VB/IB) ; tranche le poste médiane.
3. `pollless-1927` — polls de création supprimés, risque faible.
4. `putspin-2015` — latence de réveil FIFO (compteurs hits décisifs).
5. `interleave-1720` — `vertices` 1,77 ms, cache décodage.
6. `fifoaffinity-1918` — trous attente si famine confirmée.

Non testés : `chunk0` (courbe 0/400/800 déjà tranchée, gain prédit négatif),
`texthreads-1919` (réfuté, TEXTURE-DECODE-WAIT), `vtxoffload-1916` (doublon
`interleave`), `ppuprio-posix` / `texbatch` (gain ≤1 ms non décisif).

## Guardless — écartée sans build (12/12 21:16)

Court-circuit de `guard_sampled_before_draw` : **non livrable sur
`76ae9448`** — la fonction, les passes vivantes et les clears différés
n'existent pas sur la référence Xbox (encoder unique, ordre =
enregistrement, aucun flush producteur). Le poste 0–3,6 µs/draw de
`RECORD-COMPOSITION.md` est propre à l'arbre combiné (`perf/guard`).
Aucune DLL déposée ; cf. `VARIANT-GUARDLESS.md`. Cibles suivantes sur
la référence : attente au flip (17,76 ms/image, 44,6 %) et
compilations de pipelines en jeu (spikes famille 1).

## Réalignement 76ae9448 (12/12) — file corrigée

Vérifié par `merge-base --is-ancestor 76ae9448 <branche>` + `diff --stat`
runtime. Détail : `ARCH-ALIGNMENT.md`.

**Applicable sur `c36ba73b` (diff ancré 76ae, sans base76)** — ordre inchangé :

1. `precreate-probe-2021` — spikes famille 1 (compilations en jeu).
2. `statememo-2023` — mémo BG/VB/IB sur l'encoder unique (pipeline/blend
   déjà mémoisés en base `g_cur_pipeline/g_cur_blend`).
3. `pollless-1927`, 4. `putspin-2015`, 5. `interleave-1720`,
   6. `fifoaffinity-1918`, 7. `chunkbudget-2056` ;
   conditionnels inchangés (`asyncpipe-posix-2043`, `ppuprio-posix-2041`).
   + `clearless` (`0a8dd578`) : diff ancré 76ae (clear différé dans
   l'encoder de trame, `flush_pending_clear` avant tout submit) —
   levier réel sur la passe de clear dédiée `wgpu::clear():4890`,
   gain borné ≤0,5 ms/image. À classer après `statememo`.
   Chunk : 400 est la valeur live (rejet 800 confirmé) ; `chunk0` non testé.

**Non applicable rétiré de la file** (contient l'arbre combiné base76 :
`guard`, `passes`, `crossflush`, `submitbatch`, `encoderreuse`,
`flushless`) et `guardless` (aucune structure à court-circuiter sur 76ae).
Leurs devis (passes vivantes, `flush_all_live`, batch submits) supposent
`LivePass/PendingClear`, absents de la référence.

## texmemo2 — prête (12/12)

| build-id | md5 | taille | levier | statut |
|---|---|---|---|---|
| `texmemo2-2134` | `a0e5b18b…` | 63 581 184 | mémo de bind textures par unité dans `bind_for` (vue+sampler mémorisés par unité, clé complète + passe + génération globale) ; kill-switch `PS3BASE_TEX_MEMO=0` | prête, à tester (cf. VARIANT-TEXMEMO2.md) |

Attendu : `before`/bind ↓ (poste 3,19 µs/draw, 61 % du `before`), draw ↓,
aucune texture noire/magenta ; compteurs `texmemo: saved … emitted …`
dans le bloc périodique `bind_for`. Risque clé : texture stale si clé
incomplète — contrôle `PS3BASE_TEX_MEMO=0` = rendu identique à `c36ba73b`.
Dépôt NAS `_candidates/gta/texmemo2-2134.dll(.json)` par `smbclient`
lancé dans le bac Harbor `texmemo2-build` ; md5 relu en flux identique.

## bindmemo — prête (12/12)

| build-id | md5 | taille | levier | statut |
|---|---|---|---|---|
| `bindmemo-2142` | `faf1af27…` | 63 580 160 | mémo du dernier SetBindGroup par passe dans `bind_for` (groupe + index 0 + passe + génération + dyn[4]) ; kill-switch `PS3BASE_BIND_MEMO=0` | prête, à tester (cf. VARIANT-BINDMEMO.md) |

Attendu : `before`/bind ↓, `record` ↓, rendu identique à `c36ba73b` ;
compteurs `bindmemo: skipped … emitted …` (cumul) dans le bloc
périodique `bind_for`. Risque clé : groupe périmé après clear/éviction
si invalidation manquante — contrôle `PS3BASE_BIND_MEMO=0` = rendu
identique à `c36ba73b`. Dépôt NAS `_candidates/gta/bindmemo-2142.dll(.json)`
par `smbclient` lancé dans le bac Harbor `bindmemo-build` ; md5 relu
en flux identique.
