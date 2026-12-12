# Extrait de logs — session console de référence (Xbox, DLL c36ba73b)

Source : `/tmp/opencode/xbox-proof/ref-mesure/ps3base.log` (42641 lignes, md5 aab20720dd2b5e09822d9045c884dc85), fenêtre de marche 114,085-168,694 s. Lignes filtrées sur les marqueurs `vpad file`, `build: id`, `SPIKE`, `slowframe`, `pipelines created`, `bgcrea` (variante `SLOWCREATE pipeline` en repli, `pipelines created` absent de ce log).

## vpad file + build: id
I   0.114369 [ 6812] build: id unversioned
I   4.383952 [  580] input: vpad file: cross at 1.00s for 0.60s
I   4.383957 [  580] input: vpad file reloaded: 1 presses
I  12.636671 [  580] input: vpad file: cross at 1.00s for 0.80s
I  12.636679 [  580] input: vpad file: cross at 3.00s for 0.80s
I  12.636683 [  580] input: vpad file reloaded: 2 presses
I  24.886609 [  580] input: vpad file: cross at 1.00s for 0.80s
I  24.886615 [  580] input: vpad file: cross at 3.00s for 0.80s
I  24.886621 [  580] input: vpad file: cross at 5.00s for 0.80s
I  24.886624 [  580] input: vpad file reloaded: 3 presses
I  37.136660 [  580] input: vpad file: cross at 1.00s for 0.80s
I  37.136668 [  580] input: vpad file: cross at 4.00s for 0.80s

## SPIKE (fenêtre de marche)
(aucune ligne SPIKE dans la fenêtre — cohérent avec metrics.md : 0 spike > 500 ms)

## slowframe (fenêtre de marche, 27 lignes présentes — 5 premières)
I 114.186288 [ 4260] slowframe: present gap 56.1 ms: draw 21.3 (tex 0.3, hash 0.0), present 0.0, fence 0.0, draws 1069, pipelines 0, uploads 0 (0.0 MB), copies 0
I 115.078184 [ 4260] slowframe: present gap 52.8 ms: draw 44.5 (tex 1.6, hash 0.1), present 0.0, fence 0.0, draws 1133, pipelines 0, uploads 12 (0.6 MB), copies 0
I 116.109237 [ 4260] slowframe: present gap 64.1 ms: draw 53.6 (tex 1.2, hash 0.0), present 0.0, fence 0.0, draws 1032, pipelines 0, uploads 22 (0.5 MB), copies 0
I 120.155887 [ 4260] slowframe: present gap 50.1 ms: draw 24.6 (tex 0.3, hash 0.0), present 0.0, fence 0.0, draws 938, pipelines 0, uploads 0 (0.0 MB), copies 0
I 120.569635 [ 4260] slowframe: present gap 59.5 ms: draw 19.5 (tex 0.2, hash 0.0), present 0.0, fence 0.0, draws 940, pipelines 0, uploads 0 (0.0 MB), copies 0

## pipelines created / SLOWCREATE pipeline
W   4.820471 [ 4260] wgpu: SLOWCREATE pipeline vp a3eca6425d1d8345 fp 2b5e76a250d9a35a 144.5 ms
W   6.415294 [ 4260] wgpu: SLOWCREATE pipeline vp 1123da4b4ae7dbe3 fp 88f36af86d95d527 149.5 ms
W   6.576108 [ 4260] wgpu: SLOWCREATE pipeline vp c4de2e7c3dd37c3e fp d962a5a2efcab5cd 140.7 ms
W  39.219756 [ 4260] wgpu: SLOWCREATE pipeline vp 1123da4b4ae7dbe3 fp 0f2884791d39b17b 46.7 ms
W  42.654816 [ 4260] wgpu: SLOWCREATE pipeline vp ef4b650b501ed828 fp d962a5a2efcab5cd 414.2 ms
(16 lignes SLOWCREATE pipeline au total dans le log, 0 ligne « pipelines created » : format différent de la sortie Linux.)

## bgcrea (fenêtre de marche, 307 lignes présentes — 3 premières)
I 114.189097 [ 4260] wgpu: appels/trame: wbuf=0 wtex=0 bgcrea=0 texcrea=0 viewcrea=0 bufcrea=0 sampcrea=0 submit=0 poll=0 enccrea=0 passcrea=0 (delta fenetre 5000 draws / 1 trames, frame 36)
I 114.382288 [ 4260] wgpu: appels/trame: wbuf=0 wtex=5 bgcrea=2 texcrea=1 viewcrea=0 bufcrea=0 sampcrea=0 submit=0 poll=0 enccrea=0 passcrea=0 (delta fenetre 5000 draws / 1 trames, frame 36)
I 114.575896 [ 4260] wgpu: appels/trame: wbuf=0 wtex=11 bgcrea=4 texcrea=2 viewcrea=0 bufcrea=0 sampcrea=0 submit=0 poll=0 enccrea=0 passcrea=0 (delta fenetre 5000 draws / 1 trames, frame 36)
