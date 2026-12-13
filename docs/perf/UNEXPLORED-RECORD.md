# UNEXPLORED-RECORD — record 17,7 ms/img (~1 074 draws, `76ae9448`)

Analyse statique, aucun run. Déjà élagués : `SetPipeline` (:4426), `SetBlendConstant` (:4582). `mirror-lite` a gaté sondes backend (`_PROBES/_CLOCKS`, nul attendu) ; rien ci-dessous n'est dans ses lots ni les leviers gelés. Les petits draws (60 %) paient ces coûts fixes comme les gros.

| # | Idée (site) | Gain | Image identique | Pourquoi jamais fait |
|---|---|---|---|---|
| 1 | **winlite** : `texture_regs()` 1×/unité au lieu de 2 ; mip précalculé au décodage ; slots hors masque non zéro-initisés | **0,3–0,9 ms/img** | Oui : mêmes valeurs transmises | `win` ~2 µs/draw « non attaqué » ; 0.8.207 a magentaïsé — corrigé jamais bâti |
| 2 | **residprobes** : gater queue `draw()` backend (`seen.count`, `sh_seen`, anneau 64) + instrumentation RSX fin de bloc (2 horloges, 4 `fetch_add`/draw) | 0,15–0,3 ms/img | Oui : logs seuls (`drawprof2` réactivable) | `_PROBES` n'a gaté ni queue ni bloc win |
| 3 | **pipepre** : `pipe_memo` (:1293) avant les 2 `g_*_words.count` + `atomic` (:1247/1252) | ≤0,12 ms/img | Oui | memo 0.8.201 sans réordonner les gardes d'entrée |

Écartées : encodage rejoué (bundles fermés) ; zéro persistant slots déclarés sans données (fréquence inconnue).

## `winlite`
Bloc mirror (`rsx_renderer.cpp:4263`) : relevé unique par unité `fp->textures`, `mir_tex_offset/main` remplis au 1er passage même si `ht` absent (corrige 0.8.207), mip précalculés dans le `Texture` décodé, `texture[]` hors masque non zéro-initisés. Kill-switch `PS3BASE_WINLITE=0` = `76ae9448` exact. Critère : Δdraw ≤ −0,3 ms (IC95<0), pixel identique ; abandon si <0,1 ms.
