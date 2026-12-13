# FPS30-RISK — `GOWA_FPS_UNLOCK=30` (13/12)

**Vitesse fidèle, granularité non.** À 30 fps < refresh (60), `timestep()`
n'est jamais appelé (`fps <= refresh+0,5` ⇒ `return false`, `fps_unlock.cpp:205`) :
seul `pace()` endort 33 ms. `DT_RAW`, `DT_CHANNEL`, `ELAPSED_TB`, `LAST_TB`,
`TIME_FLAGS` ne sont pas écrits ; le timestep d'origine (0x2d0258) mesure le
temps réel. Vitesse réelle conservée, pas de 33 ms (physique/animations/entrées
2× plus grossières). Le log « timestep floor 1/30 s » annonce un plancher tenu
par le pacer, pas écrit.

**Défaut seul inerte.** `apply_env()` (main.cpp:242) écrit `GOWA_FPS_UNLOCK=1`
(défaut settings.ini) avant tout `config()` : la ligne 52 ne suffit pas. Lancer
avec la variable externe `GOWA_FPS_UNLOCK=30` et vérifier `GOWA_FPS_UNLOCK=30`
dans `settings: applied` ; sinon rien n'est testé.

**Garde-fou à moitié.** Hash v1.12 faux ⇒ WARN `fps unlock timestep guard
disabled…` et timestep coupé, mais `fps_unlock_active()` ignore `verified()` :
le flip `0x102` reste immédiat et pace à 30. Sur une autre image le levier
s'active quand même (gel Minecraft 4/4, cb3fcf08, absent de main).

**Lire** p50 des gaps (`frames.bin`, attendu 33 ms) et % d'images > 50 ms
(Σ `rsx: flip`). **Abandon** si p50 > 40 ms, ou si `fps: stats … game/wall raw`
≠ 1,00 (jeu ralenti/accéléré).

Log attendu : `fps: fps unlock: frame limiter at 30.00 fps,
timestep floor 1/30.00 s`.
