# NEXT-LEVERS-PPU — après `storefast2` (13/12, aucun run)

> **CLOS (13/12).** `storefast2-2045` est **rejeté** : p50 49,9 ms (base 42,6 / `opt3b` 39,1), pics ≥50/≥60 ms 587/41 par min (48/21 et 11/11). La **famille chemin mémoire rapide** est close (`STOREFAST2-RESULT`) ; `stackos-2500` et `stack3-2700` sont condamnées par construction. Document historique : il ne propose plus de run.

`MainThread` = 84–94 % d'un cœur, 0,18 % `lwmutex` : le PPU calcule. `-O3` mesuré,
non validé (médiane 42,6 → 39,1 ms, pics ≥60 ms inchangés) ; il manque **5,7 ms de gap ≈ 5,1 ms de CPU**
pour p50 < 33,4. Seul un levier ≥ −5,1 ms change la classe à lui seul.

**Audit de `storefast2`.** La branche garde la comparaison exacte et paie un CAS
par ligne ; les −5 à −8 ms de `PPU-FIX` supposent la comparaison supprimée sur
page non armée. Tel quel : **−2 à −4,5 ms**, donc probablement marginal seul.
Lire `hits/slow` avant de conclure.

**Décision.** Échec de `storefast2` (< −4,6 ms) → **GPR/CR en locaux** (−3 à
−7 ms), le seul levier structurel restant qui peut changer la classe. Réussite →
empiler **`ppufast`** (−1 à −3 ms, même DLL) ; si p50 ≤ 33,4, s'arrêter ; sinon
GPR/CR.

Hors classement : HLE/natif (retire des instructions), à trancher par
`ppuprof-1902`.

| Levier | Gain CPU PPU | Risque fidélité | Jours | Existe déjà | Classe seul ? |
|---|---|---|---|---|---|
| `storefast2` : chemin rapide de `store_range` (97 cy/store) | 6–13 % ; 2–4,5 ms (14–23 % ; 5–8 si la comparaison saute) | moyen : CAS sûr, famine théorique, pas de marque orpheline | fait (3–5) | branche `perf/storefast2`, DLL 2045 non lancée | limite : non à l'audit, oui si ≥5,5 |
| `ppufast` : chemin rapide inline dans `ops.h` | 3–9 % ; 1–3 ms | faible-moyen : même handshake, jamais seule | 2–3 | queue de `storefast2`, même DLL | non |
| GPR/CR en locaux (codegen) | 9–20 % ; 3–7 ms | moyen : cohérence aux appels/hooks/signaux, spills | 5 | `ctx.gpr[]` (`codegen.py:10`), rien | limite : oui au haut (7) |
| Portes de debug sur chaque store (`cw::`, `sleepers`, `getenv`) | 3–4 % ; 1–1,5 ms | très faible : diagnostic seulement | 0,5–1 | `codewatch.h`, `st32` | non (bon stack) |
| Wrapper d'entrée réservé aux ~30 sites hookables | 2–4 % ; 0,8–1,5 ms | faible : liste figée au lift | 1–2 | `hook_flags` (`codegen.py:756`) | non |
| `Context` : lr/ctr/cr collés aux gpr | 1–3 % ; 0,4–0,9 ms | très faible : layout seul | 0,5 | `Context` +1 Ko | non |
| CR packé 32 bits + fusion cmp/branche | 1–2 % ; 0,3–0,8 ms | faible : sémantique CR0/CR1/XER | 2 | `cr_get/cr_set` (`ops.h`) | non |
| Peephole `lis+ori/addi`, `addi+load`, `load+store` | 1–2 % ; 0,3–0,7 ms | moyen : liveness, aliasing | 2–3 | aucun passe | non |
| `call_indirect` : ring global + `call_once` + lookup | 1–2 % ; 0,3–0,8 ms | très faible : ring atomique | 1 | ring `ppu_runtime.cpp:369` | non |
| PGO sur le code généré | 1–3 % ; 0,3–1,0 ms | faible : image identique | 1 | `-O3` fait, PGO non | non |
| `lwarx/stwcx` | ~0 ; <0,1 ms | faible : sémantique de réservation | 1–2 | `ppu_ops.cpp:111/149` | non (3 paires/image) |
