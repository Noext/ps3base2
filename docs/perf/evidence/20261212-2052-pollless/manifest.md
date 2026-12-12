# Session 20261212-2052-pollless — archive durable

Source : `/root/Dev/ps3/xbox-proof/precreate-session/` (A/B pollless, ordre BA).
Archivée le 2026-12-12 avant écrasement par la session suivante.

> Note : `precreate-session/` est réécrit à chaque session ; logs écrasés par la session suivante si non archivés. Cette copie fait foi.

## Build-ids et DLL déployées

| Manche | build-id | DLL déployée (partage) | md5 | taille |
|---|---|---|---|---|
| A (réf.) | `unversioned` | `dll-gta-ref-c36ba73b.dll` | `c36ba73beeb2ce327c031a3249c4a6ff` | 69 076 418 |
| B (pollless) | `pollless-1927` | `smb:_candidates/gta/pollless-1927.dll` | `3646bdb00db4eb8b30faf6233681b2c9` | 68 598 164 |

Vérifié en session (`session.log`) : DLL manche A/B sur le partage, `c36ba73b` restaurée et prouvée entre manches et en fin de session.

## Heures (heure locale console, 2026-12-12)

- Verrou pris 20:52:12 ; manche B 20:52:21–20:55:26 ; manche A 20:55:26–20:59:10 ; verdict 20:59:14.
- Captures B : t0 20:54:08, t30 20:54:39, t60 20:55:09. Captures A : t0 20:57:23, t30 20:57:53, t60 20:58:23.

## Verdicts

- **precreate (compteurs)** : `rejete` — « B shader_dumped_walk=[2] != 0 » ; « B#0 pipelines(created) marche 96->107 non plat ». Max frame : B 164,3 ms (A 108,4 ms). Voir `verdict.json` / `verdict.md`.
- **apparié fps** : `adopte` avec prudence (fenêtres non comparables) — fps +9,57 %, draw médian −5,58 ms. Voir `metrics-paired.json` / `metrics-paired.md`.

## Contenu archivé

`A/` et `B/` (`ps3base.log`, `nav.log`, `t0/t30/t60.png`, `precreate-extract.txt`, `purge.log`, `share-md5.txt`), `session.log`, `processes.json`, `verdict.*`, `metrics-paired.*`, `prev-md5.txt`. Total < 50 Mo, aucun gros binaire. Exclus volontairement : `hdr`/`jar` (jeton CSRF de session).

## Autres dossiers en sursis (vérifié 2026-12-12)

Réécrits par défaut à chaque session, **non archivés** au moment de cette copie : `bindlayout-session/` (17:20), `frametimeline-session/` (18:00), `session-precreate1711b/` (18:47). `smoke-203017/` et `smoke-203426/` : petits, pas de réécriture par défaut constatée.
