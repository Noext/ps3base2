# FPS30-INERT — pourquoi aucune ligne `fps unlock` (13/12)

**Pas d'`apply()`.** Le seul point qui journalise est `verified()`, atteint uniquement par
`fps_unlock_timestep` (`fps_unlock.cpp:201`), enregistré comme garde sur `0x2d0258` par
`install_patches()` (`hooks.cpp:656`).

**La porte.** `hooks::init()` sort avant, sur
`if (std::getenv("PS3BASE_GAME_HOOKS") == nullptr) return;` (`hooks.cpp:1428`). En UWP/Xbox
rien ne pose cette variable — seuls `hooks.cpp` et `profile_gowa.cpp` la lisent — donc la garde
n'est jamais installée : ni INFO, ni WARN. Même trappe déjà payée par gta-sa-port
(`docs/dev/patch-ne-s-installe-pas.md`, §1).

**Le reste est correct.** `config()` : `atof("30")=30`, `on`, `fps=30`, `follow_refresh=false`
(l.51-59). L'index généré concorde : `out/ppu/mc_028.cpp:5607` teste `hook_flags[0][0xb0016]` =
`(0x2d0258-0x10200)>>2`. Le hash est vérifié au premier appel : un désaccord aurait crié. Le flip
(`rsx.cpp`, base76 l.252) appelle `fps_unlock_active/target`, jamais `fps_unlock_timestep` : le
pacer 30 tournait, et à 24,2 fps il ne bridait pas. Les 39,6 ms sont le coût du jeu.

**Correction d'une ligne** (`hooks.cpp:1428`) :

```cpp
if (std::getenv("PS3BASE_GAME_HOOKS") == nullptr && !(std::getenv("GOWA_FPS_UNLOCK") && std::atof(std::getenv("GOWA_FPS_UNLOCK")) > 1.5)) return;
```

Message exact : `fps: fps unlock: frame limiter at 30.00 fps, timestep floor 1/30.00 s`.
Elle ouvre aussi les trois autres patches.
