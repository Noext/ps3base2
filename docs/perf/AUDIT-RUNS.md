# AUDIT-RUNS — les leviers étaient-ils armés ?

Périmètre : 20 runs `gta_walk` xbox soumis de 22:00 à 02:05 (16 finis, 1 avorté, 3 en file). **Aucun journal ne porte la ligne `features:`** (le build `e47cb7f7` n'a jamais tourné) : l'activité est établie par les compteurs propres au levier, puis par `strings` de la DLL déposée (NAS, en flux) et le code du commit.

**Aucun run exécuté n'a de levier cuit absent** : la nuit n'a rien perdu par inertie, mais par empilement. 331/334/335 activent memmove **et** ringfast ensemble — la conclusion « ringfast ne donne rien » est donc sans support ; `gta-2dc2ca3f` (#329) est le seul run mono-levier interprétable, et ringfast n'a jamais tourné seul bien que `gta-a0af9756` existe. #321 est indéterminé : ses compteurs ffifast sont conditionnés par `PS3BASE_CALL_COUNTERS`, impossible en console, et affichent 0. #317 est avorté. Cull et SSBO n'ont aucun run exécuté ; #339 et #342 sont armés par défaut, #340 est une pile à six changements.

**Levier inactif : 0 run à jeter pour ce motif.** Au total 5 runs exécutés ne valent rien (331/334/335 empilés, 321 non prouvé, 317 avorté) ; **12 restent valides**. **À recompiler figés** : `gta-774f62f9` (census seul), `frustumcull-0515`, `frustumcull-guards-0723`, `gta-86e8c6e38838` (cull 0 %).

| run (h locale) | build-id | md5 | levier | actif | preuve | valeur |
|---|---|---|---|---|---|---|
| 22:07 #302 | `gta-76ae94483762` | `340b677f` | aucun (référence) | n/a | aucun compteur ; DLL sans `GOWA_MEMMOVE_HLE` ni `GOWA_RINGFAST` | valide (base) |
| 22:07 #303 | `gta-ea91273a5e32` | `995096be` | audio coupé | oui | aucune ligne `WASAPI`/`audiofast` | valide (borne, non fidèle) |
| 22:28 #308 | `gta-047ee618a52d` | `a487a4a2` | audiofast | oui | `WASAPI output opened … device write 1024 frames` | mesurable |
| 22:28 #309 | `gta-1f2a1d7bde4b` | `ee99301e` | audioprio | oui | `audioprio: tid 17300 prio 2 -> -1` | mesurable (nul) |
| 22:28 #310 | `stackop-2600` | `c931f573` | -O3+GPR | oui | `strings` : ni `GOWA_MEMMOVE_HLE` ni `GOWA_RINGFAST` | mesurable (hors 5) |
| 22:36 #313 | `ppuprof-1903` | `ca89c8af` | sonde ppuprof | oui | `ppuprof armed (default on)`, `samples=59999`, `top=…` | mesurable (sonde) |
| 22:58 #316 | `gta-f8838a4ea608` | `1bfd6f67` | audiofast2 | oui | `audiofast: lat_ms=23.9 … drops=31` ; 6 × `skipping a period` | mesurable, critère `drops=0` raté |
| 23:00 #317 | `gta-07762f448688` | `4267222b` | stackaudio | — | avorté, aucun journal | à jeter |
| 23:09 #318 | `gta-5f88d226c0ad` | `064fe4d3` | drawfast | oui | 9 387 `submit(frame): enter` ≈ 1/image | mesurable |
| 23:23 #321 | `gta-ff21b89e533a` | `0c46de69` | ffifast | **indéterminé** | `ffifast: setidx=0 setvb=0 setvb_skip=0` (compteurs sous `PS3BASE_CALL_COUNTERS`) | à jeter (non prouvé) |
| 23:36 #323 | `gta-d2bac1f32b5f` | `ffc67969` | aucun (base A) | n/a | aucun marqueur de levier | valide (base) |
| 23:36 #324 | `gta-f882bc03603b` | `ccdee11a` | aucun (base B) | n/a | idem | valide (base) |
| 23:42 #327 | `gta-40f2084188d6` | `7ff37301` | aucun (réplique stackop) | n/a | `strings` sans marqueur | valide (réplique) |
| 23:51 #329 | `gta-2dc2ca3fef68` | `16203588` | memmove | **oui** | `replaced by host memmove`, 71 400 000 served, 0 lifted | mesurable (seul levier) |
| 00:05 #331 | `gta-76c510789414` | `1a0728f6` | memmove+ringfast | oui (2) | `replaced by host memmove` + `ringfast: on`, 72,7 M served, 327 680 calls | à jeter (2 leviers) |
| 00:45 #334 | `gta-b7f244d62dc2` | `719348ce` | memmove+ringfast | oui (2) | idem, 74,1 M served | à jeter (2 leviers) |
| 00:45 #335 | `gta-a45f11f7b7fb` | `45e72d11` | memmove+ringfast | oui (2) | idem, 52,8 M served | à jeter (2 leviers) |
| 01:10 #339 | `gta-9ee67092f597` | `383cac0c` | SSBO | armé (défaut ON) | `strings` `PS3BASE_SSBO` ; `ssbo_enabled()` ON sauf `0` | en file, aucune mesure |
| 01:10 #340 | `gta-774f62f9d6a4` | `552c52bb` | 5 leviers + census | oui (6) | `GOWA_MEMMOVE_HLE`, `GOWA_RINGFAST`, `ringfast: on`, `ffifast:` | en file ; compteurs seuls, Δ inattribuable |
| 01:49 #342 | `gta-2118a1502fdd` | `5558f7af` | cull 25 % | armé (cuit) | `cull: … fraction`, `kCullFractionDefault=25.0` | en file, aucune mesure |
