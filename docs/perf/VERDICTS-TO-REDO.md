# VERDICTS-TO-REDO — biais d'ordre BA (aucun run)

Témoin A/A BA (`witness-1950`) : Δfps **−9,48 % à code égal** (seuil ±2 %, `aa-noise.json` biais-suspect). En BA la 2e manche gagne ~9,5 % ; tout « rejet » BA de cet ordre est suspect, les IC ne corrigent pas un biais systématique.

**Priorité** (ABBA, 16 min/session) : **P1** `unifone-hist-2332` (b) ; **P2** `finishgate-fix-0038` (c, seulement après rebuild vérifiant les buckets au binaire — 0 ligne en session) ; **P3** `pollless-2120` (c, optionnel). P1+P2 = 32 min. `pipecache` (ABBA) et `nopace` tiennent.

| Candidat | Ordre | Mécanisme indépendant | Classe |
|---|---|---|---|
| `pipecache-disk-2350` | ABBA | Δgap −1,83 ms [−3,19 ; −0,66] ; max 581→180 ms | (a) |
| `nopace-hist-0124` | BA | Δ≥3 vb +37,1 pts [33,6 ; 40,4] ; `waits=0` | (a) |
| `unifone-hist-2332` | BA | Δdraw −1,25 ms IC inclut 0 ; ≥50 ms plat ; fps −5,9 % < biais | (b) **P1** |
| `finishgate-fix-0038` | BA | Δgap +4,06 ms ; buckets absents (0 ligne) | (c) **P2** |
| `pollless-2120` ×2 | BA | aucun Δgap/Δdraw formel ; fps −17 % | (c) **P3** |
| `gridanchor-hist-0025` | BA | err p50 ≈300 µs ; `k_resync` 27,8 % | (d) |
| `framebudget-hist-0117` | BA | sonde seule : 3 vb=draw, ≥4 vb=attente | (d) |
| `fifospin-hist-0214` | BA abort | `spins=sleeps=0` : code mort | (d) |
| `spikestack2-0157` | BA abort | — | (d) |
