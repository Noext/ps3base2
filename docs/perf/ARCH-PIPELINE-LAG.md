# ARCH-PIPELINE-LAG — record décalé d'une trame (analyse, aucun run)

**Verdict : plafond 17,7 ms, réaliste ≈7–17 ms selon la file de flip invitée — jalon ≤5 % possible, ≈0 impossible ; complexité/risque élevés.** Recorder séparé, submits ordonnés, image identique +1 trame.

## 1. Doubler

`DrawInputs` emprunte tout : `vdata`/`idx_out` (ring hôte Vulkan), `g_vp_constants` global, `vs/lits/fs` locaux, `conv` thread_local. Snapshot : uniforms+indices copiés ; `vdata` empruntable (ring hôte déjà 2 slots, profondeur 1). Wgpu ×2 : `g_stageu`, encoder, passe, `g_cur_*` ; ring : pool existant (+64 Mio) ; bind groups par trame ; `host_pixels` épinglés. Cibles persistantes **non doublées** ; créations : recorder seul.

## 2. Frontière

File profondeur 1, capture fin de draw RSX. Recorder : `submit(N)` → copie présent(N) → `begin(N+1)`. Feedback intra-trame inchangé (même encodeur). `clear`/`make_targets` : contexte de leur trame, tête recorder ; aucun global muté pendant N. Condition : invité sans attente par flip (file profondeur 1 ⇒ gain 0, +33 ms). Sonde flip→premier draw d'abord.

## 3. Gain

VB-SAVING-SIM : k=17,7 dépasse ≤5 % de A (seuil 9,0), limite A1 (15,6) ; ≈0 : 34,8–49,8 ms, hors plafond. Réel : k ≤ min(17,7 ; travail masqué), borne basse FIFO hors wgpu ≈6,9 ms. ≥4 vb (26,8 %) : attentes 43–118 ms, inchangées.

## 4. Risques

`g_frame_no` prof-3 s seulement : pas un serial (fixer d'abord) ; cache BG clé sur pointeur ring → thrash ; `present_frame` doublé à dédupliquer ; captures décalées vs Vulkan ; +64 Mio/512 Mio ; kill-switch au bord de trame.

## 5. Prototype

`PS3BASE_WGPU_LAG=1` (0 = actuel) : file profondeur 1, snapshot, recorder unique, lag adaptatif. Critère : hash N (serial) = Vulkan N.

| Cas | k (ms/img) | ≥3 vb | ≥4 vb |
|---|---|---|---|
| Plafond SIM | 17,7 | A ≤5 % oui, ≈0 non ; A1 limite | surestimé (attentes) |
| Borne FIFO | ≈6,9 | < 9,0 (A) : non garanti | ≈ inchangé |
| Requis | 9–16 jalon ; 35–50 objectif | — | — |
