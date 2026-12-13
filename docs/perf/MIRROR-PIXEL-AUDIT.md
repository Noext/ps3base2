# MIRROR-PIXEL-AUDIT — mirror-lite (`bdc566d7`) : NON PROUVÉ

**Trou réel, à dire avant 11:10.** Aucune preuve pixel : session 0452 = 8 PNG (t0/t20 × 4 bras), aucun verdict consigné — alors que `MIRROR-LITE-DECISION.md:19-21` exigeait « Comparer pixel à pixel A vs B avant toute décision ». Mesuré sur coût/cadence, jamais sur rendu.

## Code : lots image-neutres par construction

**Clé bind group** (`wgpu_backend.cpp:172-187,4090-4111`) : hash 64-bit = bucket seul ; `memcmp` complet des 49 `uint64_t` (`:179`) — **collision ⇒ faux hit impossible**. Champs : pointeurs vue/sampler (≤44) + 4 tailles uniformes + ring — clé historique exacte (dyn/offsets hors clé, au hit `:4107`). `_BE` borne 44, overflow = draw abandonné + log (`:3085`). Mémo invalidé à chaque purge (`:194-214,866-869`) ; éviction texture ⇒ purge avant libération des vues (`:2731`). Clé incomplète = aucune trace interne : détectable seulement par comparse.

**`_STAGEU`** (`:435-480,3768-3803`) : sans zero-fill, mais blocs à offset exact, taille exacte (`:3801`) ; `realloc` ratée ⇒ écriture directe, aucun octet perdu (`:3780`). Gaps lus seulement si un shader dépasse `size`.

**Sondes/`_DUMMY`/`_MISC`** : pur log/compteurs, aucun effet sur bindings ; dummy gardé aux unités non lues (`:3849-3862`) ; `vhighest` = bit haut = scan (`:4813`).

## Preuve minimale (même DLL, ON/OFF env `PS3BASE_MIRROR_LITE=0/1`)

```
scripts/xbox-pixel-campaign.sh --count 200 --interval 0.2 <dll> mirror-pixel-audit
python3 scripts/xbox-pixel-proof.py --pairs <OUT>/on <OUT>/off --min 200
```

~6–8 min. 0 écart = preuve OK ; ≥1 paire = divergent.
