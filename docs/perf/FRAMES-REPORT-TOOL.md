# `frames_report.py` — dépouillement par image de la sonde `frames.bin`

**Quoi.** `tools/frames_report.py` lit un `frames.bin` (magic `GFRM1`,
enregistrements de 80 octets écrits par `rsx::present`, `runtime/src/gpu/rsx_renderer.cpp:5993-6033`, uniquement si `GOWA_SESSION`) et produit, par image, `gap, draw, tex, vertices, indices, bind, record, copy, complete, present, fence, gpu, draws, uploads, pipelines, copies`, plus le résumé médiane/p95/p99/max de `gap` et `draw`, l'histogramme vblank (≤33,4 / 33,4–50 / ≥50 ms), la liste des images >33,4 ms avec poste dominant (draw/gpu/fence/present/autre), les corrélations (Pearson) gap↔draw/uploads/pipelines/copies/gpu/fence et les tops uploads/pipelines/copies. Sorties JSON + Markdown + CSV.

**Usage**

```sh
python3 tools/frames_report.py <frames.bin|dossier-session> \
    [--json rep.json] [--markdown rep.md] [--csv images.csv] \
    [--threshold MS] [--top N] [--from SEC] [--to SEC]
```

Exit 0 si le fichier est lisible, 2 sinon — y compris fichier tronqué : magic absent, moins de 2 enregistrements complets (durée indéfinie), valeur non finie (NaN/Inf) ou durée ≤ 0 sur la fenêtre : refus propre sur stderr, jamais de traceback. Une queue partielle (< 80 o) est signalée et ignorée seulement si ≥ 2 enregistrements complets subsistent. Le résumé Markdown est toujours imprimé sur stdout. Test : `python3 tools/test_frames_report.py` (fixture synthétique, 12 records : reset, queue partielle, magic absent, tronqués) — 31 PASS, 0 FAIL.

**Format vérifié dans le code.** `t` (double, uptime s), 12 float (`gap, draw, tex, vertices=phase[3], indices=phase[1], bind=phase[7], record=phase[6], copy, complete, present, fence, gpu`), 6 uint32 delta (`draws, skipped, uploads=upload_frame, upload_kb=(upload_bytes)>>10, pipelines, copies`). `tex/vertices/indices/bind/record` sont des sous-postes de `draw` : jamais additionnés à `draw`.

**Limites.**
- `fence` et `gpu` sont des instantanés posés uniquement par le présentateur Vulkan (`presenter.cpp:544,557`) : sur Xbox/D3D12-seul ils restent à 0.0 ; l'outil le signale.
- Les compteurs `Stats` sont remis à zéro tous les 60 présents (`rsx_renderer.cpp:6067+`) : le delta suivant déborde. Ces records sont marqués `reset_boundary` et exclus des stats `draw` et des tops uploads/copies (`gap` reste valide).
- Flush tous les 120 records : une queue <120 images peut manquer en cas de crash ; une queue partielle est comptée et ignorée (si ≥ 2 enregistrements complets subsistent, sinon refus exit 2).
- Temps en float32 et deltas tronqués en uint32 : précision ~0,1 % pour `gap`, réelle pour les gros compteurs. Aucun vrai `frames.bin` n'existait sur la machine au moment de l'écriture : aucun chiffre réel ici ; le premier rapport Xbox fera foi.
