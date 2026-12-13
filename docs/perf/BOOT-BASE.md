# BOOT-BASE — bases vanilla `boot_menu`

Commits vides sur `76ae9448`, arbre `a7b3d113` :

| rôle | commit | build-id | md5 | taille |
|---|---|---|---|---|
| boot-base-1 | `45a878b1ab9b` | `gta-45a878b1ab9b-e3b0c4` | `0034830de3fc82f156bdb921e2dac3ca` | 71 956 480 |
| boot-base-2 | `3effa21d71a8` | `gta-3effa21d71a8-e3b0c4` | `05344f733d0b36687f33b7b52421b834` | 71 956 480 |

NAS `_candidates/gta` : DLL + JSON, md5 relu = bac.

Lift `/w/lift/out-gta/ppu`, régénéré 13/12 21:54 UTC (85 fichiers, 141 497 672 o, digest `13e005c6765dd8519809bead8a5ad381`) : celui des 72,0 Mo, pas des 63,6 Mo. `.text` A = B = `90ae4461f8838ccd05839817f5b4b3d0` = base `d2bac1f`/`f882bc` (même lift).

Protocole : 3 runs `boot_menu` 240 s/build-id ; `draws/image` et textures par tranche 30 s [60;180]. Stationnaire si < 5 % entre tranches et runs : `boot_menu` devient la référence de coût par draw ; sinon on reste sur la bande de contenu.
