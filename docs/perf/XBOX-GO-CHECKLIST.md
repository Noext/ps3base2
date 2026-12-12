# Xbox A/B bindlayout — checklist go/no-go (audit 2026-12-12 16:27 +01:00, sans console)

Verdict : **NO-GO** tant que les cases « bloquant » ne sont pas levées. Protocole :
`XBOX-BINDLAYOUT-PROTOCOL.md` §1-9 (critère ≥2 % fps stable ou `draw` −0,5 ms/img,
0 crash ; marche `ly-@0.20:62` 60 s, nav `draws>1M` + `flips>2000`, captures
`t0/t30/t60`, restauration `c36ba73b` par md5 relu après chaque manche, trap EXIT).

- [x] **B conforme** — `artifacts/xbox/ps3base_uwp-bindlayout-clean-1435.dll`
  md5 `587b4646ac44bceacf97ffc9d9621b49`, 63 689 728 o, PE AMD64 delta 0,
  `wgpu_native` 53, build-id `bindlayout-clean-1435` (`dll-preflight.py` = fiche
  `BINDLAYOUT-IDENTITY.md`, `origin/perf/bindlayout-clean@6613a56c`).
  ⚠ `artifacts/blclean/` ne contient que `.ps1`/`.exe` rejeu, aucune DLL.
- [x] **Sondes OFF par défaut (pas absentes)** — `PS3BASE_LEDGER_PROBE` ×1,
  `PS3BASE_CALL_PERF` ×2, `critpath` ×4 présents en gates `getenv!=nullptr`
  (B comme A) ; critpath `g_on=false` sans `GOWA_CRITPATH`. Ne pas poser de
  sentinelles `probe_gpu`/`ledger`/`critpath`, sinon manche contaminée.
- [x] **Chunk 400 par défaut** — `uwp_entry.cpp:396-398` (`ps3base_uwp_main`,
  seul chemin shell) force 400 ; 800 (l.204) est dans `gpu_preinit` jamais
  appelé. **Ne pas poser `PS3BASE_WGPU_CHUNK_DRAWS`** (ni script, ni `.ps1`).
- [x] **A conforme** — `artifacts/gta/dll-gta-ref-c36ba73b.dll` md5
  `c36ba73beeb2ce327c031a3249c4a6ff`, 69 076 418 o ; partage `gta-unif` relu
  = ce md5 (lecture seule, rien modifié).
- [ ] **BLOQUANT — défaut B du script faux** : `B_MD5_DEFAULT=2596c37f…`
  (l'ancien `bindlayout-1411`) dans `xbox-bindlayout-transfer.sh:16` ; passer
  explicitement `587b4646ac44bceacf97ffc9d9621b49` à `deploy`.
- [ ] **BLOQUANT — protocole périmé** : pointe encore sur `bindlayout-1411`
  et l'ancien `artifacts/xbox/c36ba73b-ref.dll` (supprimé) ; corriger vers
  B `587b4646…`/63 689 728 o et A `artifacts/gta/dll-gta-ref-c36ba73b.dll`.
- [ ] **BLOQUANT — pas de script de session A/B** : seul `xbox-chunk150-session.sh`
  (monocandidat, sentinelle `chunk150`) existe ; écrire/adapters B propre
  (2 manches, restauration entre chacune, rollback §7).
- [ ] **BLOQUANT — console tenue** : `console.lock` = `lego …16:25:51`
  (session `lego-session3.sh texdec`, pids actifs), `flock -n` = occupé.
  Attendre `free` + `fuser` vide ; aucun Grove local (vérifié par portail
  au lancement seulement).
- [ ] **Bloquant go** — autorisation superviseur (§8 corrigée B) non obtenue.

## Commande exacte de session (après corrections + go)

```sh
# A puis B, même prise de verrou, restauration md5 prouvée entre manches
/root/Dev/ps3/xbox-proof/scripts/xbox-bindlayout-transfer.sh \
  deploy <lien-signe-B> 587b4646ac44bceacf97ffc9d9621b49
# … manche B (nav, marche ly-@0.20:62, t0/t30/t60, log) …
/root/Dev/ps3/xbox-proof/scripts/xbox-bindlayout-transfer.sh restore-a
/root/Dev/ps3/xbox-proof/scripts/xbox-bindlayout-transfer.sh \
  verify c36ba73beeb2ce327c031a3249c4a6ff
```

Phrase superviseur : protocole §8, remplacer B par `bindlayout-clean-1435`
(md5 `587b4646…`, 63 689 728 o), ajouter « lock libre au go » avant envoi.
