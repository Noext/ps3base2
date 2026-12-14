# TWO-UNMEASURED — `ringmap-fix-0638` et `winlite-0651`

Aucun des deux n'a été mesuré : tous deux ont été mis en file puis annulés
(`seq 144` `ringmap-fix-0638`, `seq 148` `winlite-0651`), `attempts=0`,
« annulé (queued → aborted) », 13/12 08:55–08:56 UTC. Aucun journal ne porte
leur build-id ni `ringmap: mode=` ; `winlite: units=` n'existe que dans
`140-mirrorwin-0816.log` (2 leviers) : `reg_reads = units`, 1,56 unité/draw.

| build | poste | changement | gain attendu | mesuré | risque |
|---|---|---|---|---|---|
| `ringmap-fix-0638` | transport FIFO | ring `mappedAtCreation` par segment, écriture directe aux offsets ; supprime le `memcpy` `g_stageu` + `QueueWriteBuffer` | 1,5–2,5 ms/img | non | `ring_upload:858` capture `buf = g.ring` **avant** la promotion du frais : la 1re écriture de chaque segment écrit dans le frais et lie l'ancien ring → 1 draw/segment sur des octets périmés |
| `winlite-0651` | encodage draw FIFO | bloc mirror : un seul `texture_regs`/unité, mips précalculés au décodage, `memset` de `DrawInputs` retiré | 0,3–0,9 ms/img | non | magenta (0.8.207) ; réglage cuit ON, aucun repli automatique |

**Sûreté.** Rien ne prouve l'image : md5/sha256, relecture NAS et ARMABLE
prouvent le fichier, pas les pixels. Les kill-switch sont des variables
(`PS3BASE_RING_MAP`, `PS3BASE_WINLITE`), inutilisables en console : les deux
leviers valent ON cuit. `ringmap` garde un repli latché, `winlite` aucun.

**Recommandation.** Aucun run dédié. `winlite` est borné par son compteur
(1,56 lecture/draw, ≈0,1 ms, sous son critère de 0,3 ms) et son frère
`mirror-lite` a mesuré zéro : clore, ou greffer gratuitement. `ringmap` a le
seul budget FIFO réel (transport `stageu` 2,5–4,3 µs/draw) mais casse
l'identité buffer↔octets : **recompiler après correctif de `ring_upload`**,
puis bande 950–1 150 draws/img, coût par draw, ≥3 runs ABAB, captures t0/t20
identiques.
