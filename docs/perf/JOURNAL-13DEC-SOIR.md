# JOURNAL 13DEC SOIR — cinq runs du même créneau, aucun ne passe

> **objectif** : 0 image ≥60 ms, <5 ≥50 ms/min, p50 ≤ 39 ms, bande rouge vide ;
> **aucun run ne l'atteint ce soir ; le meilleur est `audiooff` (6,0 / 29,3 / 40,6)**.

Méthode commune : intervalles `wgpu: submit(frame): enter`, 180 dernières
secondes, `scripts/xbox-verdict.py` (OSD tesseract + pixels rouges). Chiffres
relevés, pas rejoués ici, tous du même créneau.

| run | build | p50 | ≥50/min | ≥60/min | max | OSD FPS/AVG |
|---|---|---:|---:|---:|---:|---|
| #271 | `hostprio` seul (`gta-523aa5cf79d6`) | 47,1 | 312,7 | 17,3 | 135,3 | 22/46 |
| — | `hostprio` + `-O3` (`gta-37655d71d5e4`) | 40,5 | 26,0 | 9,0 | 124,6 | 27/39 |
| — | base vanilla `76ae9448` (`gta-76ae94483762`) | 41,4 | 78,0 | 29,3 | 110,3 | 27/38 |
| — | `audiooff` seul (`gta-ea91273a5e32`) | 40,6 | 29,3 | 6,0 | 80,5 | 24/40 |
| #270 | `audiooff` + priorité (local) | 37,5 | 13,7 | 5,3 | 174,9 | 25/39 |

## Contexte

- **(a)** `hostprio-3000` (#270) contenait deux changements (audio-off + priorité) : **non interprétable**, 37,5 ms n'est attribuable à aucun des deux.
- **(b)** Drapeaux de build **identiques** entre le bac et l'atelier : 4 643 octets de `.text` diffèrent, tous dans `cellAudio`.
- **(c)** La **base s'est dégradée** en soirée (≥60/min 11 l'après-midi, 29,3 ce soir) : tout doit être apparié dans le même créneau.
- **(d)** L'audio n'est pas un blocage : **187,5 écritures WASAPI/s, 0,85 ms/période**, surcoût réparti (`AUDIO-MECHANISM`).
- **(e)** La bande rouge **ne discrimine pas** : un seul pic suffit, `g_spike` n'est jamais remis à zéro (`VALIDATION-TABLE`).
- **(f)** En file : `audiofast` (47 écritures/s, son conservé), `audioprio`, `stackop`. Prêts : `plafond` (diagnostic), `fphost` (sonde), `hostenc`, `nothrottle`.

## Lecture

`audiooff` seul (6,0 ≥60/min) bat la priorité seule (17,3) et la base (29,3) :
le son coupé porte l'essentiel de l'écart, mais reste **au-dessus de zéro**.
C'est un diagnostic, **jamais livrable**. Prochaine mesure : `audiofast`
(47 écritures/s), seul levier fidèle qui garde le son.
