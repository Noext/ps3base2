# PPUPROF-REPORT

`ppuprof-1900` écrit toutes les 60 s `ppuprof: samples=… inv_pure=… syscall=… top=adresse:part,…` et `ppuprof: pairs=appelant->appelé:part,…`. `scripts/xbox-ppuprof-report.py` lit le journal (fichier ou stdin), moyenne les parts pondérées par `samples` sur toute la fenêtre, résume inv_pure/syscall, affiche le top 15 des fonctions et les 10 couples.

Classes : `0x3000xxxx` liblv2/attente, `0x32xxxxxx`/`0x33xxxxxx` drivers Sony, `0x00010200–0x006fdb5c` jeu, `0xffff0000+` helpers runtime, reste inconnu — part de chacune donnée.

Verdict : jeu > 60 % → le PPU calcule ; liblv2 > 40 % → temps dans nos attentes ; une fonction > 25 % → suspecte, nommée via `--symbols`.

**Nommer et classer juste.** `docs/perf/FN-MAP.md` porte les plages réelles des 9 images ; `--module-map docs/perf/FN-MAP.md` les charge (0x34–0x37 ne sont plus « inconnu » mais libfs/libvdec/libsmvd2/libspurs_jq → drivers). `scripts/xbox-fn-map.py` traduit un `top=` en `module/f_ENTREE+offset` + fichier, et son `--symbols-out` alimente `--symbols`.

Tests : `scripts/test_xbox_ppuprof_report.py` (27 cas, fixture deux fenêtres). Aucun run.
