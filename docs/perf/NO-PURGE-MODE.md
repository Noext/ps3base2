# Mode `--no-purge` — mesurer sans purge

## Pourquoi

La purge par manche supprime `shader_cache/wgpu-words.bin` (+pipeplan/
pipecache). Les leviers qui lisent des mots persistés (`precreate`,
`precreate-walk`, `pipecache`) démarrent à froid : `missed≈105` clés,
`created≈0` au chargement — levier inopérant, compteur sans preuve
(`PRECREATE-WALK-SESSION.md` §3, hasars 7f7f1cb3).

## Modes (`PURGE_MODE`)

- **`all`** (défaut) : purge prouvée avant chaque manche (§6).
- **`none`** (`--no-purge`/`NO_PURGE=1`) : aucune purge ; journal
  `PURGE SAUTEE (--no-purge)` + inventaire (taille, date session, md5 si
  ≤1 Mo). Pour tout levier exigeant des mots persistés (modèle joueur réel :
  le jeu a déjà tourné, le cache est rempli).
- **`first`** (`--purge-first-only`) : purge avant la 1re manche seule —
  amorce→mesure (1 froide mesurée, suivantes chaudes).

## Non comparable

`purge-state.txt` (`differe=1` purgée/`0` sautée) est relu au verdict, qui
**refuse** froid contre chaud. Toutes purgées ou toutes sautées ne sont
comparables qu'**entre elles, dans cette session** — jamais entre modes.
