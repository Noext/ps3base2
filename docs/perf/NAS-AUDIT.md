# NAS-AUDIT — `_candidates/gta/` (37 DLL, 36 JSON au `dir` du 12/12 soir)

Inventaire en flux `smbclient` (aucun run, aucune DLL copiée sur noext) :
JSON relus octet pour octet, recoupés avec `PREFLIGHT-ABI.md`, `EXEC-PLAN.md`,
`STACK-PLAN.md`, `FIDELITY-MATRIX.md`. Md5 des 5 dépôts récents
(`async-20261212`, `ppuprio-20261212`, `frames-timeline-2050`, `ringsize-2144`,
`vslots2-2156`) revérifiés en flux (`-Tc - | tar -xOf - | md5sum`, recoupé
`get /dev/stdout`) : tous conformes aux JSON. 🟢 lançable tel quel ·
🔴 à retirer (proposition, rien supprimé). Taille `.json` ≠ taille NAS = écart
noté ; md5 court = 8 hex.

| build-id | md5 (8) | taille (o) | commit | levier | préflight | build-id runtime | modèle | doublon de | session prévue | verdict connu |
|---|---|---|---|---|---|---|---|---|---|---|
| witness-1950 🟢 | 078a9bb5 | 63578112 | 76ae9448 | témoin (aucun patch) | OK | chaîne lue | posix | — | **S0 A/A** | A/A session 0 |
| statememo-2023 🟢 | bec0359f | 63579648 | c193a295 | mémo état wgpu/draw | OK | non documenté | posix | — | **S1** | file S1 |
| pollless-2120 🟢 | 530358f9 | 63578624 | 9487ca86 | polls wgpu supprimés | OK | non documenté | posix | remplace 1927 | **S2** | file S2 |
| clearless-2011 🟢 | 8439c557 | 63580672 | 0a8dd578 | clear différé/sauté | OK | non documenté | posix | — | **S3** | file S3 |
| chunkbudget-2056 🟢 | ed7c509e | 63578624 | 3e0abdce | flush à budget temps | OK | chaîne lue | posix* | — | **S4** | file S4 |
| texbatch-2050 🟢 | ec613397 | 63580160 | 072f0b1f | uploads texture bornés | OK | non documenté | posix | — | **S5** | file S5 |
| pollonce-2110 🟢 | 0032ed50 | 67831095 | 0fba47bf | pollless + poll fin chunk | OK | non documenté | posix | delta de S2 | **S6** (si S2 non rejetée) | file S6 |
| frames-timeline-2050 🔴* | a30f2e6c | 63591936 | 08d3889e | sonde timeline seule (aucun levier) | OK* | ❌ préflight lit « unversioned » | posix | remplace 1812 (absent du NAS) | **T** timeline | sonde déposée, smoke log exigé* |
| earlypresent-2040 🟢 | 8a398524 | 63579648 | 1774f13c | tail après Present | OK | chaîne lue | posix* | — | — | hors file, préflight OK |
| sublock-2140 🟢 | bab27c60 | 63579136 | cb782281 | verrou présentation 2 vb | OK | non documenté | posix | — | — | reportée (latence) |
| texbudget-2145 🟢 | 90351e58 | 63578624 | 5bbf7733 | budget cache tex 768 Mo | OK | chaîne lue | posix | — | — | hors file, risque VRAM |
| ringbatch-2137 🟢 | dfbdea2c | 63579648 | 330f6d16 | batch ring uploads | OK | non documenté | posix | — | — | hors file, préflight OK |
| ringsize-2144 🟢 | 106ab596 | 63578624 | 1f9a8ee4 | ring upload 64 → 128 Mo | OK (relu NAS) | chaîne lue | posix | — | — | hors file, risque mémoire |
| submitbatch2-2126 🟢 | 8784aeb0 | 63579648 | 41c125da | 1 QueueSubmit/trame | OK | non documenté | posix* | — | cond. (non assignée) | déposée, préflight OK |
| texmemo2-2134 🟢 | a0e5b18b | 63581184 | aa8d7179 | mémo bind textures | OK | chaîne lue | posix* | voisin S1 | cond. (non assignée) | déposée, préflight OK |
| vslots2-2156 🟢 | aaa60b32 | 63578624 | e04b696b | vertex entrelacé 1 buffer | OK (checks) | non documenté | posix* | — | — | hors file (P2, FIDELITY) |
| fifoaffinity-1918 🟢 | e1b2c015 | 63580160 | a5544817 | affinité RSX FIFO | OK | non documenté | posix | — | — | hors file |
| putspin-2015 🟢 | 53f762bc | 63579648 | cf110be0 | spin sur put RSX | OK | non documenté | posix | — | — | hors file |
| texthreads-1919 🟢 | c4aa47fc | 63579136 | 72c8ab69 | threads texture =8 (posix) | OK | chaîne lue | posix | =1811 en posix | — | hors file, « réfuté » EXEC-PLAN |
| procprio-2117 🟢 | 0d3dcac1 | 63579136 | 3f9fbe82 | priorité processus | OK amendé (K32=78) | chaîne lue | posix | — | — | hors file, tolérance ciblée |
| async-20261212 🟢 | b188c1f6 | 63584768 | 698af0d8 | pipeline async (rebuild id ≤16 car.) | OK (relu NAS) | chaîne lue | posix | = 1931 = posix-2043 (garder celui-ci) | — | hors file (P2), id corrigé |
| ppuprio-20261212 🟢 | d27e9798 | 63579136 | e458dfb0 | priorité threads PPU (rebuild id ≤16) | OK (relu NAS) | chaîne lue | posix | = posix-2041 = e458dfb0 win32 (garder celui-ci) | — | hors file, id corrigé |
| asyncpipe-1931 🔴 | 32e5ba46 | 63584768 | 698af0d8 | pipeline async | OK | chaîne lue (1931 lu OK) | posix | = async-20261212 = -posix-2043 | — | doublon, à retirer |
| asyncpipe-posix-2043 🔴 | 1b8589ed | 63584768 | 698af0d8 | pipeline async | OK | ❌ « unversioned (explicite) » lu, chaîne présente | posix | = async-20261212 | — | doublon + unversioned, à retirer |
| ppuprio-posix-2041 🔴 | 80b0b453 | 63579136 | e458dfb0 | priorité threads PPU | OK | ❌ « unversioned » lu, chaîne présente | posix | = ppuprio-20261212 | — | remplacée, à retirer |
| e458dfb0-2026-12-12 🔴 | 64877ba5 | 64480768 | e458dfb0 | priorité threads PPU | REFUSÉ (durci) | chaîne lue | **win32** | = ppuprio-20261212 (même commit) | — | crash boot prouvé |
| texthreads-1811 🔴 | fdb55195 | 63621120 | 9295fdd7 | threads texture =8 | REFUSÉ (durci) | chaîne lue | **win32** | = 1919 | — | crash boot prouvé |
| pollless-1927 🔴 | 3646bdb0 | 68598164 | 9487ca86 | polls wgpu supprimés | OK (queue COFF) | non documenté | posix | remplacée par 2120 | — | ne pas tester |
| pollless-probe-2009 🔴 | f215d616 | 68619211 | 9487ca86+08d3889e | pollless + sonde frames | OK | ❌ lu « unversioned » | posix | delta sonde de 2120 | S2 conf. seule | smoke-test exigé |
| precreate-probe-2021 🔴 | 3395c736 | 63601664 | cbca494d | precreate pipelines au load | absent (strings seul) | chaîne présente | posix | remplace 1711d | — | hors file, préflight absent |
| precreate-1711d 🔴 | e1e2d768 | 63588864 | — (pas de commit) | precreate | OK (1 ligne) | non documenté | posix | remplacée par probe | — | à retirer avec la probe |
| vtxcache2-1839 🔴 | 57268e84† | 64439808 | — (pas de JSON) | cache vertex | OK (PREFLIGHT-ABI) | non documenté | posix | réf. ABI | — | neutre, déjà jugée |
| vtxoffload-1916 🔴 | 17e72927 | 63583232 | f3692a4c | vertex offload | OK | non documenté | posix | = interleave-1720 | — | doublon |
| interleave-1720 🔴 | 5edcf7f7 | 63587840 | ee4fc5e1 | vertex entrelacé | OK | chaîne lue | posix | = vtxoffload-1916 | — | rejeté provisoire |
| chunk800-1807 🔴 | 1ca387d1 | 63578624 | 668ebdee | chunk draws =800 | OK | chaîne lue | posix | famille chunk | — | rejeté (−4 %) |
| chunk1600-1812 🔴 | d806128d | 63578624 | b4d4af04 | chunk draws =1600 | OK | chaîne lue | posix | famille chunk | — | prédit ≤ chunk800 |
| chunk0-2050 🔴 | a7711871 | 63578624 | 1db0c3f7 | chunk draws =0 | OK | chaîne lue | posix | famille chunk | — | prédit ≤ chunk800 |

\* modèle déduit du toolchain/preflight du JSON (champ `thread_model` absent).
† md5 de `PREFLIGHT-ABI.md`, aucun JSON sur le NAS pour `vtxcache2-1839`.
\* `frames-timeline-2050` : VERDICT préflight OK dans son JSON, mais
l'extracteur y lit « unversioned (explicite) » (id de 20 car.) — session T
invalide si le log affiche `build: id unversioned` (`XBOX-TIMELINE-SESSION.md`
§5) : prouver la chaîne au log avant toute mesure.

**0 o / tronqués : aucun restant.** `async-20261212` (signalé 0 o) et
`ringsize-2144` (signalé 16 777 216 o tronquée) à l'audit précédent sont
redéposés complets, avec JSON, md5 revérifiés en flux. Seule DLL sans JSON :
`vtxcache2-1839`. **Aucune suppression constatée** : les 35 DLL précédentes
sont toujours là (+ `ppuprio-20261212`, `frames-timeline-2050` = 37).
tgz (`wgpu-native-unifone`, `guestprio-*`, `out-gta-unifone`, `clearless-tree`) :
pas des candidates, hors périmètre.

**Build-id : clos (12/12, correctif extracteur).** Cause prouvée : un id
≥17 car. poussait le littéral `ID UNVERSIONED` dans la fenêtre `anchor+40`
de `extract_build_id()` → faux « unversioned explicite » malgré des xrefs
correctes. Correctif : lecture à l'ancre exacte (chaîne adjacente à
`unversioned`) — `async-20261212`, `ppuprio-20261212`, `asyncpipe-posix-2043`,
`ppuprio-posix-2041`, `witness-1950` relus correctement en flux NAS ;
`c36ba73b` reste « unversioned explicite » (accepté, aucun id adjacent).
Tests : `tools/test_dll_preflight_build_id.py`. Les 4 fichiers longs ne
sont plus suspects côté extracteur (`pollless-probe-2009`,
`frames-timeline-2050` idem, vérifiés au même bloc de littéraux).

## Réellement lançables aujourd'hui (commande + md5 vérifié en flux)

```sh
# S0 A/A témoin (A fixe md5 c36ba73beeb2ce327c031a3249c4a6ff) :
FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --aa --order ABBA \
  smb:_candidates/gta/witness-1950.dll aa
# witness-1950 : 078a9bb5926204a7d0c6e8a62d18beab (63578112 o)

# S1..S6, gabarit commun (--require-aa --order ABBA, EXEC-PLAN.md) :
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json \
FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=<md5 B> B_SIZE=<taille> EXPECT_B_ID=<id> \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh
  --require-aa --order ABBA smb:_candidates/gta/<id>.dll <tag>
# S1 statememo-2023   bec0359fa4ea988612d410bc2b90b07d 63579648
# S2 pollless-2120    530358f9fac90480e67323bd9fa987f2 63578624
# S3 clearless-2011   8439c557931c962c6eb294542e2192d5 63580672
# S4 chunkbudget-2056 ed7c509e8a2e8ad65a8eb384da145a3e 63578624
# S5 texbatch-2050    ec613397cad765877b15f7f149ab2018 63580160
# S6 pollonce-2110    0032ed50bcdfda153cc157247758d12b 67831095 (si S2 non rejetée)

# T timeline (sonde seule, XBOX-TIMELINE-SESSION.md ; smoke log d'abord) :
FRAMES_MD5=a30f2e6cb3ad40841dd660c0f1a1e638 FRAMES_SIZE=63591936 \
EXPECT_ID=frames-timeline-2050 \
/root/Dev/ps3/xbox-proof/scripts/xbox-frametimeline-session.sh <source flux> timeline
```

Hors file 🟢 sans session assignée (même gabarit, **ne pas lancer sans
session**) : `earlypresent-2040` `8a398524…`, `texbudget-2145` `90351e58…`,
`ringbatch-2137` `dfbdea2c…`, `ringsize-2144` `106ab5961eb8281e891544b055cb00d5`,
`fifoaffinity-1918` `e1b2c015…`, `putspin-2015` `53f762bc…`, `texthreads-1919`
`c4aa47fc…`, `procprio-2117` `0d3dcac1…`, `vslots2-2156`
`aaa60b325a92d8cdba8f253f7ea78617`, `async-20261212`
`b188c1f6a836ceb6b7c13c938d4dc652`, `ppuprio-20261212`
`d27e97980f1639b107d1b1f1907a44ea` ; conditionnelles non assignées :
`texmemo2-2134` `a0e5b18b…`, `submitbatch2-2126` `8784aeb0…` (md5 courts :
reprendre le JSON NAS, ne jamais deviner). Le script refuse (exit 2) tout
md5 illisible.

## À retirer (proposition — rien supprimé)

win32 qui crashent au boot (`e458dfb0-2026-12-12`, `texthreads-1811`) ;
doublons remplacés par les rebuilds à id corrigé (`asyncpipe-1931`,
`asyncpipe-posix-2043`, `ppuprio-posix-2041`) — garder `async-20261212` et
`ppuprio-20261212`, seuls rescapés de leur famille ; build-id suspect restant
(`pollless-probe-2009`) tant que le smoke-test n'a pas prouvé la chaîne au log
(`frames-timeline-2050` : garder pour T, même preuve exigée) ; doublons et
déjà jugées (`chunk1600-1812`, `chunk0-2050`, `pollless-1927`,
`vtxoffload-1916`, `vtxcache2-1839` sans JSON, `chunk800-1807`,
`interleave-1720`) ; sans JSON complet (`precreate-probe-2021`/
`precreate-1711d` remplacées). Garder un seul fichier par levier
(`pollless` : 2120 ; vertex : ni l'un ni l'autre sans retest motivé).
