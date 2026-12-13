# UNIFONE-HIST — session A/B (histogramme, critère unique)

Bras A **officiel** : `_candidates/gta/frames-hist-2332.dll`
(md5 `fbb1c43f067fded4ce823aa051a0584a`, build-id `frames-hist-2332`, branche
`perf/sessionframes@26b5b47b`). L'ancienne `frames-hist-2155` est **obsolète**
sans les chaînes `GOWA_FRAMES_HIST` (ASCII+UTF-16 absents, vérifiés en flux) —
conservée sur NAS, ne pas supprimer sans accord. Bras B :
`unifone-hist-2332.dll` (md5 `ab65a9a4cc88b046193827d8ca2c5d1c`, branche
`perf/unifone-hist@dc857a18` = `8eee2f81` + sonde portable). Les deux portent
la sonde (chaînes présentes ASCII+UTF-16, vérifiées dans le bac) ; préflight
gta OK (12 DLL, KERNEL32=77) sur les deux. Armement : sentinelle
`LocalState\sessionframes` (le runtime ne lit jamais `env.txt`) ; preuve par
manche : `sessionframes armed` dans `LocalState\session\ps3base.log`.

## Commande exacte

```sh
cd /root/Dev/ps3/xbox-proof
A_SRC='smb:_candidates/gta/frames-hist-2332.dll' \
A_MD5=fbb1c43f067fded4ce823aa051a0584a \
A_SIZE=63591936 \
EXPECT_A_ID=frames-hist-2332 \
B_MD5=ab65a9a4cc88b046193827d8ca2c5d1c \
B_SIZE=63593984 \
EXPECT_B_ID=unifone-hist-2332 \
./scripts/xbox-fair-ab-session.sh --probe frames-hist --require-aa --order ABBA \
  'smb:_candidates/gta/unifone-hist-2332.dll'
```

(source B en `smb:` — md5 relu en flux par le script ; sinon déposer le
fichier local et passer son chemin, md5 vérifié de la même façon.)

## Verdict attendu (3 lignes)

```
spikes/min A=… vs B=…   (images ≥50 ms/min, route identique)
p99 A=… vs B=…          (ms, ligne hist_* des frametimeline-summary.txt)
conclusion: levier unifone validé si spikes/min B < A et p99 B ≤ A
  (sinon : contre-épreuve PS3BASE_UNIF_ONE=0 sans rebuild).
```

Validité : `hist_total` par manche = flips de la fenêtre (sinon histogramme
invalide) ; A1 vs A2 ≤2 % requis par le script.
