# Readback/OSD Xbox : coût par trame

Logs (précreate A/B, bindlayout, smoke-203426) : `fullscreen copy #` 1 546 lignes entre 5,5–34,3 s (≈1/flip, écart médian 17 ms) puis 0 : sonde CPU `PS3BASE_WGPU_DRAW_PROBES` (scan 64 Kio + log), pas de readback GPU. `frame published #` tous les 30 (log seul). `presentdiag` 1 Hz, parcours mémoire. `readback`/`poll_until`/`map` : 0 occurrence ; le readback synchrone (`read_frame`, attente ≤50 ms) n'est jamais appelé. `submit(frame)` : 2 lignes/flip (8 786 lignes).

Code : `fps_overlay=3` (sentinelle, `uwp_entry.cpp:424`) active les feeders `overlay::stats` (2 atomiques/draw) et le panneau rasterisé sur la copie host (`ps3base_uwp_read_frame`) ; aucun readback GPU ni log fps sur Xbox (bloc surface niveau 1 inatteignable). Le fps OSD vient de `lv2::rsx_flip_count()`. Le readback d'affichage réel est asynchrone (anneau 3 tampons, copie 3,7 Mio + memcpy/trame, sans attente) : chemin d'image, pas diagnostic.

Coût : overlay/sondes <0,1 ms/trame ; readback async ≤~1 ms (borne, non mesurée ; `slowframe` fence 0,0). Variante `fps_overlay=0` testable, mesure intacte, gain ≈0. Variante sans readback d'affichage : flips/draws toujours mesurables, écran figé, gain ≤3 % — seule sonde perf utile.
