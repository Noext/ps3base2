# REHEARSAL-1005 — répétition à blanc 10:05 (aucun run, aucune console)

**Chaîne verdict sur archive `fair-session-mirror-lite-hist-0452` : passe à blanc
sans crash.** `xbox-window-check` exit 1 (fenêtre KO : span 17,6–18,9 s < 20 s,
n≥300 OK) puis `xbox-session-verdict.sh` exit 2 (même motif, chiffres émis),
`xbox-gap-verdict.py` exit 0, `xbox-vb-dist --match-draws 10` exit 0.
Brut : ≥3 vb 36,3 %→31,0 % (Δ−5,2), ≥4 vb 3,0 %→4,7 % (Δ+1,7).
Apparié ±10 % : ≥3 vb 26,0 %→12,7 % (Δ−13,3), ≥4 vb 2,2 %→2,6 % (Δ+0,5).
Source `gap` estimée (GFRM1 seul, pas de GVBS1) — cohérent branche B.

**Dry-runs** : variante B complète exit 0 ; pixel `--dry-run` exit 0.
Syntaxe `bash -n`/`py_compile` OK. md5 scripts conformes (`ff4e9d51…`
fair, `2dd40e93…` pixel). Aide OK partout.

**Variables** (`xbox-fair-ab-session.sh`) : obligatoires si override A :
`A_SRC:401`, `A_MD5:403` (32 hex), `EXPECT_A_ID:406` ; si `A`/`B` en `smb:` :
`A_SIZE:466` / `B_MD5:481` (32 hex) exigés, `B_SIZE` optionnel mais scellé
si fourni. Défauts : `WALK_SCHED=ly-@0.20:25:266`, `CHARGE_BAND=999:291`
(donc 1000 explicite requis), `BUDGET` ABBA=960 `:338`, `EXPECT_B_ID`
vide=tout-sauf-A `:445`. Pixel : `CAND_MD5` obligatoire en smb/url.

## Corrections avant 10:05

1. **CRITIQUE branche B** : le tag `mirror-lite-hist-0452` vise
   `fair-session-mirror-lite-hist-0452/` existant (archive 0452) ;
   `mkdir -p` + `: > session.log` (`:749`) l'écraserait sans garde.
   Renommer le tag (ex. `mirror-lite-est-1005`) ou `OUT=` explicite neuf.
2. **Branche A littérale** (`<À-COMPLÉTER>`) : exit 2 `B_MD5 malformé`
   — attendu ; compléter les 4 valeurs (md5/taille/id B) avant tout dry-run.
3. **`xbox-session-detached.sh` n'a pas de `--dry-run`** : `option inconnue`
   exit 2. Le dry-run se fait sur `xbox-fair-ab-session.sh` direct.
4. **`--source vb` invalide** pour `xbox-vb-dist` (exit 2 ; choix :
   `auto|gvbs|log|gap|csv`). Utiliser `--source gap` (B) / `auto` ou
   `gvbs` (A, GVBS1 requis sinon n=0 exit 3). `xbox-session-verdict.sh`
   utilise déjà `--source gap` en dur (`:95`) — ne pas improviser.
5. Garde de tour en dry-run : `|| true` masque un REFUS (console non
   rendue) mais exit 0 global — relire la ligne `tour dry-run` avant tir.
