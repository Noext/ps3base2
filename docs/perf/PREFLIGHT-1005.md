# Préflight 10:05 — 13-12-2026

**INUTILISABLE — A=`frames-hist-vb2-0838` (GFRM1+GVBS1) × B=`mirror-lite-hist-0452` (GFRM1 seul) : formats `frames.bin` incompatibles.**

Flux NAS, aucun run. `xbox-nas-verify.py` : 3/3 présents, md5 conformes, ARMABLE. `xbox-hist-verify.py --counters GVBS1,vblanksync,GFRM1` : `GVBS1`/`vblanksync` présents uniquement dans vb2 (×1/×2) ; absents de 2332 et mirror-lite (INCOHERENTE). `xbox-vb-dist.py`/`xbox-gap-verdict.py` lisent GVBS1 apparié (test synthétique) ; paire mixte ⇒ Δ vb refusé / estimé étiqueté.

| DLL | Taille (o) | md5 | NAS | Format |
|---|---|---|---|---|
| `frames-hist-vb2-0838` | 63 596 032 | `bcd3b1aec8c8050fd6978519c431e589` | présent, ARMABLE | GFRM1+GVBS1 |
| `frames-hist-2332` | 63 591 936 | `fbb1c43f067fded4ce823aa051a0584a` | présent, ARMABLE | GFRM1 seul |
| `mirror-lite-hist-0452` | 63 610 368 | `e9844786ee6b70f277859a64b62103d0` | présent, ARMABLE | GFRM1 seul |

Utilisable à 10:05 : A `frames-hist-2332` × B `mirror-lite-hist-0452` (GFRM1 seul des deux côtés). vb exacts des deux côtés : manquant un bras B GFRM1+GVBS1 (absent du NAS).
