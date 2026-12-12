# Xbox A/B bindlayout — go/no-go (audit 12/12 16:27, sans console)

**NO-GO.** Critère (protocole §5) : ≥2 % fps stable ou `draw` −0,5 ms/img, 0 crash ; marche `ly-@0.20:62` 60 s, captures `t0/t30/t60`, restauration `c36ba73b` (md5 relu) après chaque manche.

- [x] **B conforme** : `artifacts/xbox/ps3base_uwp-bindlayout-clean-1435.dll`, md5 `587b4646ac44bceacf97ffc9d9621b49`, 63 689 728 o, PE AMD64 delta 0, `wgpu_native` 53, build-id `bindlayout-clean-1435` (= fiche `BINDLAYOUT-IDENTITY.md`). ⚠ `artifacts/blclean/` n'a aucune DLL (`.ps1`/`.exe` rejeu).
- [x] **Sondes OFF, non absentes** : `PS3BASE_LEDGER_PROBE`×1, `PS3BASE_CALL_PERF`×2, `critpath`×4 présents mais gateés `getenv` (critpath auto OFF sans `GOWA_CRITPATH`). Aucune sentinelle `probe_gpu`/`ledger`/`critpath`.
- [x] **Chunk 400** : `uwp_entry.cpp` (`_main`) le force ; 800 est dans `gpu_preinit` jamais appelé. Ne pas poser `PS3BASE_WGPU_CHUNK_DRAWS`.
- [x] **A + partage** : `artifacts/gta/dll-gta-ref-c36ba73b.dll` md5 `c36ba73bee…`, 69 076 418 o ; partage `gta-unif` relu = ce md5.
- [ ] **Bloquant** : `xbox-bindlayout-transfer.sh:16` défaut B = ancien `2596c37f…` (1411) → passer `587b4646…` explicite ; lien signé B à créer.
- [ ] **Bloquant** : protocole périmé (`bindlayout-1411`, ancien `c36ba73b-ref.dll` supprimé) → corriger B/A, phrase d'alerte §8.
- [ ] **Bloquant** : aucun script session A/B (seul `xbox-chunk150-session.sh`, sentinelle `chunk150`) → l'écrire (2 manches, rollback §7).
- [ ] **Bloquant** : `console.lock` tenu par `lego` (`lego-session3.sh texdec`, PIDs actifs), `flock -n` KO. Attendre `free`.
- [ ] **Go** : autorisation superviseur non obtenue.

```sh
xbox-bindlayout-transfer.sh deploy <lien-signe-B> 587b4646ac44bceacf97ffc9d9621b49
# manche B… puis :
xbox-bindlayout-transfer.sh restore-a
xbox-bindlayout-transfer.sh verify c36ba73beeb2ce327c031a3249c4a6ff
```
