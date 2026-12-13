# AUDIO-FIDELITY — ce que l'invité reçoit, par variante

Chemin (`cellAudio.cpp:299-416`, `audio_hle.h:362-740`). Période **5,333 ms**
(256 éch., 187,5 Hz), 48 kHz imposé. `cellAudioAddData` est appelé par
**l'invité** (GTA : `audiops3`, 256 éch. à 22 050 Hz, **86 appels/s**) : il ajoute
`src×clamp(volume)` dans le bloc nommé par l'index invité, sous `g_lock`. Par
période : `mix_block(cur_pos)` (2ch L/R ; 8ch L+0,707·(C+BL+SL)), ×0,7 + clamp,
`audio::step` (cur_pos++, index be-u64, un `EVENT_MIX`), puis écriture WASAPI
partagée 48 kHz f32 stéréo, 100 ms, `AUTOCONVERTPCM|SRC`.

| variante | échantillons au device | appels AddData | latence | index / événements invité | verdict |
|---|---|---|---|---|---|
| `audiooff` | **aucun** (`open()` refuse sauf `GOWA_AUDIO=1` ; défaut réglages → 0) | identiques | — | identiques : `step`, index et `EVENT_MIX` tournent | **non fidèle** : silence |
| `audiofast` | mêmes octets, même ordre (1024/écriture, FIFO 8, queue gardée) | identiques | préremplissage 3×1024 = **64 ms**, ~70 ms en régime, plafond 164 ms, jamais résorbé | identiques | **non fidèle** : son en retard sur l'image |
| `audiofast2` | idem + `Pacer` ; `Skip` ne jette qu'une période si dérive > 1280 frames | identiques | **21,3 ms** tenus (lead ≤ 1280 frames) | identiques | **fidèle** (Skip = device lent) |
| `audioprio` | identiques, ni tampon ni format touchés | identiques | inchangée ; réveils tardifs → bloc répété | identiques | **fidèle**, glitch sous charge |

Preuves : `AUDIOFAST-AUDIT` (prefill :163, :174 ; `tests/audio_batch.cpp` PASS,
400→100 écritures, ASan propre) ; `audio_batch.h` `lead_max() = bucket+period`.

Seul écart d'échantillons contre la base (branches `audiofast`) : `add_data` vise
le bloc de l'index invité, pas `cur_pos` — identique quand ils coïncident, à
confirmer par md5 de `GOWA_AUDIO_DUMP`. Aucun run : code et test seulement.

**Seules `audiofast2` et `audioprio` sont livrables.**
