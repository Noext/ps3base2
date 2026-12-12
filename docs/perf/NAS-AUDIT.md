# NAS-AUDIT — `_candidates/gta/` (31 DLL annoncées, 35 vues au `dir` du 12/12)

Inventaire en flux `smbclient` (aucun run, aucune DLL copiée sur noext) :
JSON relus octet pour octet, recoupés avec `PREFLIGHT-ABI.md`, `EXEC-PLAN.md`,
`STACK-PLAN.md`. 🟢 lançable tel quel · 🔴 à retirer (proposition, rien supprimé).
Taille `.json` ≠ taille NAS = écart noté ; md5 court = 8 hex.

| build-id | md5 (8) | taille (o) | commit | levier | préflight | build-id runtime | modèle | doublon de | verdict connu |
|---|---|---|---|---|---|---|---|---|---|
| witness-1950 🟢 | 078a9bb5 | 63578112 | 76ae9448 | témoin (aucun patch) | OK | chaîne lue | posix | — | A/A session 0 |
| statememo-2023 🟢 | bec0359f | 63579648 | c193a295 | mémo état wgpu/draw | OK | non documenté | posix | — | file S1 |
| pollless-2120 🟢 | 530358f9 | 63578624 | 9487ca86 | polls wgpu supprimés | OK | non documenté | posix | remplace 1927 | file S2 |
| clearless-2011 🟢 | 8439c557 | 63580672 | 0a8dd578 | clear différé/sauté | OK | non documenté | posix | — | file S3 |
| chunkbudget-2056 🟢 | ed7c509e | 63578624 | 3e0abdce | flush à budget temps | OK | chaîne lue | posix* | — | file S4 |
| texbatch-2050 🟢 | ec613397 | 63580160 | 072f0b1f | uploads texture bornés | OK | non documenté | posix | — | file S5 |
| pollonce-2110 🟢 | 0032ed50 | 67831095 | 0fba47bf | pollless + poll fin chunk | OK | non documenté | posix | delta de S2 | file S6 (si S2 non rejetée) |
| earlypresent-2040 🟢 | 8a398524 | 63579648 | 1774f13c | tail après Present | OK | chaîne lue | posix* | — | hors file, préflight OK |
| sublock-2140 🟢 | bab27c60 | 63579136 | cb782281 | verrou présentation 2 vb | OK | non documenté | posix | — | reportée (latence) |
| texbudget-2145 🟢 | 90351e58 | 63578624 | 5bbf7733 | budget cache tex 768 Mo | OK | chaîne lue | posix | — | hors file, risque VRAM |
| ringbatch-2137 🟢 | dfbdea2c | 63579648 | 330f6d16 | batch ring uploads | OK | non documenté | posix | — | hors file, préflight OK |
| submitbatch2-2126 🟢 | 8784aeb0 | 63579648 | 41c125da | 1 QueueSubmit/trame | OK | non documenté | posix* | — | cond. au 12/12, aujourd'hui déposée |
| texmemo2-2134 🟢 | a0e5b18b | 63581184 | aa8d7179 | mémo bind textures | OK | chaîne lue | posix* | voisin S1 | cond. → déposée, préflight OK |
| vslots2-2156 🟢 | aaa60b32 | 63578624 | e04b696b | vertex entrelacé 1 buffer | OK (checks) | non documenté | posix* | — | checks OK, pas de champ préflight |
| fifoaffinity-1918 🟢 | e1b2c015 | 63580160 | a5544817 | affinité RSX FIFO | OK | non documenté | posix | — | hors file |
| putspin-2015 🟢 | 53f762bc | 63579648 | cf110be0 | spin sur put RSX | OK | non documenté | posix | — | hors file |
| texthreads-1919 🟢 | c4aa47fc | 63579136 | 72c8ab69 | threads texture =8 (posix) | OK | chaîne lue | posix | =1811 en posix | hors file, « réfuté » EXEC-PLAN |
| procprio-2117 🟢 | 0d3dcac1 | 63579136 | 3f9fbe82 | priorité processus | OK amendé (K32=78) | chaîne lue | posix | — | hors file, tolérance ciblée |
| asyncpipe-1931 🔴 | 32e5ba46 | 63584768 | 698af0d8 | pipeline async | OK | chaîne lue (1931 lu OK) | posix | = -posix-2043 | doublon |
| asyncpipe-posix-2043 🔴 | 1b8589ed | 63584768 | 698af0d8 | pipeline async | OK | ❌ « unversioned (explicite) » lu, chaîne présente | posix | = 1931 | smoke-test exigé avant A/B |
| ppuprio-posix-2041 🔴 | 80b0b453 | 63579136 | e458dfb0 | priorité threads PPU | OK | ❌ « unversioned » lu, chaîne présente | posix | rebuild de e458dfb0 | smoke-test exigé |
| e458dfb0-2026-12-12 🔴 | 64877ba5 | 64480768 | e458dfb0 | priorité threads PPU | REFUSÉ (durci) | chaîne lue | **win32** | = ppuprio-2041 (même commit) | crash boot prouvé |
| texthreads-1811 🔴 | fdb55195 | 63621120 | 9295fdd7 | threads texture =8 | REFUSÉ (durci) | chaîne lue | **win32** | = 1919 | crash boot prouvé |
| pollless-1927 🔴 | 3646bdb0 | 68598164 | 9487ca86 | polls wgpu supprimés | OK (queue COFF) | non documenté | posix | remplacée par 2120 | ne pas tester |
| pollless-probe-2009 🔴 | f215d616 | 68619211 | 9487ca86+08d3889e | pollless + sonde frames | OK | ❌ lu « unversioned » | posix | delta sonde de 2120 | confirmation S2 seulement |
| precreate-probe-2021 🔴 | 3395c736 | 63601664 | cbca494d | precreate pipelines au load | absent (strings seul) | chaîne présente | posix | remplace 1711d | hors file, préflight absent |
| precreate-1711d 🔴 | e1e2d768 | 63588864 | — (pas de commit) | precreate | OK (1 ligne) | non documenté | posix | remplacée par probe | à retirer avec la probe |
| vtxcache2-1839 🔴 | 57268e84† | 64439808 | — (pas de JSON) | cache vertex | OK (PREFLIGHT-ABI) | non documenté | posix | réf. ABI | neutre, déjà jugée |
| vtxoffload-1916 🔴 | 17e72927 | 63583232 | f3692a4c | vertex offload | OK | non documenté | posix | = interleave-1720 | doublon |
| interleave-1720 🔴 | 5edcf7f7 | 63587840 | ee4fc5e1 | vertex entrelacé | OK | chaîne lue | posix | = vtxoffload-1916 | rejeté provisoire |
| chunk800-1807 🔴 | 1ca387d1 | 63578624 | 668ebdee | chunk draws =800 | OK | chaîne lue | posix | famille chunk | rejeté (−4 %) |
| chunk1600-1812 🔴 | d806128d | 63578624 | b4d4af04 | chunk draws =1600 | OK | chaîne lue | posix | famille chunk | prédit ≤ chunk800 |
| chunk0-2050 🔴 | a7711871 | 63578624 | 1db0c3f7 | chunk draws =0 | OK | chaîne lue | posix | famille chunk | prédit ≤ chunk800 |

\* modèle déduit du toolchain/preflight du JSON (champ `thread_model` absent).
† md5 de `PREFLIGHT-ABI.md`, aucun JSON sur le NAS pour `vtxcache2-1839`.
Hors tableau : `async-20261212.dll` (0 o, aucun JSON → à retirer),
`ringsize-2144.dll` (16 777 216 o, tronquée, aucun JSON/dépôt → à retirer),
tgz (`wgpu-native-unifone`, `guestprio-*`, `out-gta-unifone`, `clearless-tree`) :
pas des candidates, hors périmètre.

## Réellement lançables aujourd'hui (commande + md5 vérifié en flux)

```sh
# A fixe (md5 c36ba73beeb2ce327c031a3249c4a6ff) — session 0 A/A :
FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --aa --order ABBA smb:_candidates/gta/witness-1950.dll aa
# witness-1950 : 078a9bb5926204a7d0c6e8a62d18beab (63578112 o)

# Puis S1..S6 (EXEC-PLAN.md) avec --require-aa, md5 B lus dans les .json ci-dessus :
# statememo-2023 bec0359f… · pollless-2120 530358f9… · clearless-2011 8439c557…
# chunkbudget-2056 ed7c509e… · texbatch-2050 ec613397… · pollonce-2110 0032ed50…
```

Le script refuse (exit 2) tout md5 illisible : ne jamais passer un md5 deviné.

## À retirer (proposition — rien supprimé)

win32 qui crashent au boot (`e458dfb0-2026-12-12`, `texthreads-1811`) ;
build-id suspect lu « unversioned » (`asyncpipe-posix-2043`, `ppuprio-posix-2041`,
`pollless-probe-2009`) tant que le smoke-test n'a pas prouvé la chaîne au log ;
doublons (`asyncpipe-1931`, `chunk1600-1812`, `chunk0-2050`, `pollless-1927`,
`vtxoffload-1916`, `vtxcache2-1839` sans JSON) ; déjà jugées (`chunk800-1807`,
`interleave-1720`) ; sans JSON complet (`async-20261212` 0 o, `ringsize-2144`
tronquée, `precreate-probe-2021`/`precreate-1711d` remplacées). Garder un seul
fichier par levier (`asyncpipe` : ni 1931 ni 2043 tant que l'unversioned n'est clos ;
`pollless` : 2120 ; vertex : ni l'un ni l'autre sans retest motivé).
