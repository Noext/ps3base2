# docs/perf — index

Navigation des documents perf (worktree `perf-final`, branche
`perf-draws-final`). Statuts : **livré** = mesure consignée et vérifiable ;
**à mesurer** = protocole/conception, aucune mesure console encore ;
**obsolète** = contredit par une mesure plus récente (bandeau en tête) ;
**historique** = journal d'époque, chiffres repris ailleurs avec correction.

| doc | résumé (une ligne) | statut |
|---|---|---|
| `RAPPORT-FINAL.md` | Synthèse perf-draws : pistes, audits PipeKey/passes, A/B Linux+D3D12, verdict Xbox (base76 rejetée). | livré (renvois §5 bis corrigés) |
| `XBOX-FRAME-DECOMP.md` | Découpage trame Xbox : RSX occupé 80 %, draw 23,7 ms, mirror 44–49 %, falaise 2→3 vb à 26,5 ms ; sonde critpath. | livré (correctif `before` en tête + §base76) |
| `XBOX-FRAME-10LINES.md` | Les 10 lignes Xbox harmonisées (26,37 fps, marges, cible −60 %). | livré (ligne 9 corrigée : cible bind textures) |
| `MIRROR-BUDGET.md` | Budget mirror pour 30/60 fps (plafonds par draws/flip). | livré (note `before` en régime) |
| `MIRROR-BREAKDOWN.md` | Ventilation mirror sonde ledger (17,4 µs/draw : chunkpost 38 %, uniforms+unités ~3,5, tail 6,0). | livré (note `before` ajoutée) |
| `BEFORE-BREAKDOWN.md` | `before` ventilé dans `rsx_renderer` (`_rd_t0`→`_rd_t1`) : bind textures 3,19 + vertices 1,73, Σ 6,21 (réf.). | livré — source du correctif `before` |
| `CHUNK-D3D12.md` | Rejeu D3D12 VM : chunk 150 meilleur, −7 à −8 % `stage_draw`. | livré (corrigé −9 % → −7/−8 %) |
| `CHUNK-VERIFY.md` | Vérification indépendante : D3D12 confirmé, table RADV de `CHUNKPOST` infirmée. | livré — source du correctif chunk |
| `CHUNKPOST.md` | Définition `chunkpost` + table RADV rejeu réel (400–800). | **obsolète** — bandeau « non vérifié » en tête |
| `LEVIERS.md` | Leviers mirror priorisés (chunk, bind, units, uniforms) et ordre de mesure. | livré (renvois `CHUNK-VERIFY`/`BEFORE-BREAKDOWN`) |
| `XBOX-CHUNK150-PROTOCOL.md` | Protocole session Xbox chunk=150 (sentinelle, A/B apparié, critères ≥2 %). | **à mesurer** — session non lancée |
| `MIRROR-PLAN.md` | Plan 5 pistes mirror (conception, aucun code). | à mesurer (conception) |
| `CALLCOUNTER-PROBE.md` | Conception sonde compteurs d'appels (sentinelle, non déployée). | à mesurer (non déployée) |
| `SPU-PROBE-DESIGN.md` | Pourquoi `EV_JOB` est vide sur GTA ; sonde SPU minimale à construire. | à mesurer (conception) |
| `MERGE-PLAN.md` | Plan de fusion `perf/*` → `unifie` (sans fusion effectuée). | historique |
| `HARNAIS-AB.md` | Harnais A/B rejeu réel (tourniquet, IC95, rejeu rep 0). | livré (outillage) |
| `JOURNAL-SUPERVISEUR.md` | Journal des pistes perf-draws (verdicts par branche). | historique |
| `profil-rejeu.md` | Ventilation rejeu réel Linux (`bind_for` 29,4 µs, cache OFF→ON). | livré (d'époque ; voir `RAPPORT-FINAL.md` §1) |
| `BINDLAYOUT-SOAK.md` | Soak 10 min blclean : nav bloquée sur titre PSN, stabilité titre 0 crash/0 erreur, monde non atteint (base76 monde OK). | livré (échec nav) |
| `BINDLAYOUT-CLEAN.md` | bindlayout propre `6613a56c` : DLL B (md5, pré-vol) + preuve monde Linux A/B appariée, caveat D3D12 contaminée. | livré |
| `evidence/` | Preuves brutes Xbox/réjeu (logs, CSV, captures, manifestes). | livré (données) |

Corrections appliquées (sans réécriture des faits mesurés) : `CHUNKPOST.md`
et `CHUNK-D3D12.md` via `CHUNK-VERIFY.md` (`03984f89`) ; `XBOX-FRAME-DECOMP.md`,
`XBOX-FRAME-10LINES.md`, `MIRROR-BREAKDOWN.md`, `MIRROR-BUDGET.md` via
`BEFORE-BREAKDOWN.md` (`49927c2f`) ; `LEVIERS.md` renvoie aux deux vérifications.
