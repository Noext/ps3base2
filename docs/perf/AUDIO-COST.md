# AUDIO-COST — où part le CPU audio, et le levier fidèle

**Chemin.** Un seul thread moteur, `cellAudio` (`prio 2` = HIGHEST). Période
**5,333 ms** = 256 échantillons à 48 kHz = **187,5 Hz**. Par période : `mix_block`
port0+port1, hash du bloc (diagnostic), `audio::step` (index + 1 événement), `out.write`
vers **WASAPI partagé**, tampon 4800 frames (100 ms),
`AUTOCONVERTPCM|SRC`. Invité : `audiops3` produit 256 éch. à **22 050 Hz** (11,6 ms)
via `cellAudioAddData`, sous `g_lock`. Attente : `sleep_until_ns`.

**Chiffres.** Mixage identique dans les deux runs (1876 blocs/5 s, 0 réveil tardif) :
l'écart est la sortie, pas le mixage.

**Coût estimé.** 12–25 µs/période → 2–5 ms/s → **0,2–0,5 % d'un cœur**, dix à vingt fois
moins que les 9,1 ms de médiane : le coût est dans audiodg/SRC, hors logs. Ligne à
ajouter : `audio: pad %u, write %llu us (max %u), mix %llu us/s` + un vrai compteur
d'underruns (Windows imprime 0).

**Levier (d).** Supprimer la conversion inutile : pas d'`AUTOCONVERTPCM` quand
`GetMixFormat` est déjà 48 kHz f32 stéréo, et livrer 1024 frames (47 envois/s) après
préremplissage. Mêmes échantillons, grille 5,333 ms intacte. Risque : format d'endpoint
différent → `Initialize` échoue (garder le repli), +21 ms de latence interne. Gain attendu
3–5 ms ; plafond = audio OFF.

| mesure (180 s) | audio ON `hp2-271` | audio OFF `hp-270` |
|---|---|---|
| fps | 21,2 | 26,5 |
| p50 / p95 / p99 (ms) | 46,6 / 54,2 / 64,1 | 37,5 / 42,7 / 48,4 |
| blocs mixés / 5 s | 1876 | 1876 |
| blocs stale / 5 s | 667 | 668 |
| réveils tardifs | 0 | 0 |
| underruns device | non mesurable (0 en dur) | — |
