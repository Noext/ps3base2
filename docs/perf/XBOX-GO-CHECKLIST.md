# Xbox A/B bindlayout — go/no-go (audit 12/12 16:27, sans console)

**NO-GO.** Critère (§5) : ≥2 % fps ou `draw` −0,5 ms/img, 0 crash ; marche `ly-@0.20:62`, captures `t0/t30/t60`, restauration `c36ba73b` (md5 relu) après chaque manche.

- [x] **B** : `artifacts/xbox/…clean-1435.dll`, md5 `587b4646…`, 63 689 728 o, PE delta 0, build-id `bindlayout-clean-1435` (= fiche). ⚠ `blclean/` sans DLL.
- [x] **Sondes OFF** : `LEDGER_PROBE`×1, `CALL_PERF`×2, `critpath`×4 gateés `getenv` (auto OFF). Aucune sentinelle sonde.
- [x] **Chunk 400** forcé par `_main` (800 = `gpu_preinit` jamais appelé). Ne pas poser `CHUNK_DRAWS`.
- [x] **A** : `artifacts/gta/dll-gta-ref-c36ba73b.dll` md5 `c36ba73bee…` ; partage relu = ce md5.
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
