# VARIANT-FINISHGATE-NTH — Finish de chunk borné tous les N chunks (BUILD only, aucun run)

Famille **finishgate** (variante bornée du rejeté). Branche
`perf/finishgate-nth`, commit candidat `1e8e5153` sur `76ae9448`
(= `c36ba73b`). **Aucun run, aucune console.**

## Paquet (NAS, relu en flux)

`_candidates/gta/finishgate-nth-0211.dll` + `.json`, dépôt
`smbclient` **depuis l'intérieur du bac** `gta-finishgate-nth-0155`
(`sbx_wzgssd4qzj`, xlarge, neuf) vers
`//192.168.100.100/xbox-dev/_candidates/gta/` (auth
`/root/.config/xbox-smb-rw.auth` en lecture-écriture, transférée dans le
bac par lien Harbor signé, jamais exposée dans la session ; octets via
`smbclient put` lancement bac).

- **md5 DLL `758a27afe57f311cecc001084221a4b9`**, taille **63 579 648 o**
  (witness-1950 : 63 578 112 o, **Δ +1 536 o**).
- **md5 JSON `ea8c60504206058ace8af936a774453c`**, 3 196 o.
- **`.text` `0x039df100`** (`VirtualSize`, objdump) ; témoin `0x39dedc0`,
  **Δ `0x340` (+832 o)**. Taille et `.text` ≈ témoin : patch seul.
- **Préflight `--profile gta` OK** : 12 DLL == référence,
  `libwinpthread-1.dll` présente (11), `KERNEL32=77`, aucun import
  interdit, delta PE 0, 6 exports dont `ps3base_uwp_main`,
  `wgpu_native.dll` 51, build-id `finishgate-nth-0211` lu à l'ancre
  exacte, modèle MinGW posix, GCC 14-posix. Chaînes
  `PS3BASE_FINISH_EVERY` et `finishgate-nth:` présentes dans le binaire.
- **Relecture NAS en flux** (bac puis noext,
  `smbclient … get <fichier> /dev/stdout | md5sum`, aucune copie locale
  durable) : bac = NAS = JSON pour la DLL (`758a27af…`) et le JSON
  (`ea8c6050…`).
- Recette témoin corrigée : `cmake/toolchain-posix.cmake`
  (md5 `8374f61c…`, GCC 14-posix via
  `x86_64-w64-mingw32-*-posix`), `poll_wait.h` build-local
  (md5 `d213cbd5…`, absent de l'arbre `76ae9448`), `out-gta` (118 Mo) +
  `third_party/wgpu-native` (13 Mo) repris du bac témoin `witness-posix`
  par lien Harbor signé, md5 vérifiés,
  `PS3BASE_BUILD_UWP_DLL=ON`, `PS3BASE_EXPORT_GATE=OFF`,
  `PS3BASE_BUILD_ID=finishgate-nth-0211`, `-j8`, `strip --strip-all`.

## Changement (`runtime/src/gpu/wgpu_backend.cpp` seul, +150/−5)

Mécanisme unique : **le cycle de chunk historique**
(`stageu_flush` + `end_pass` + `wgpuCommandEncoderFinish` +
`wgpuQueueSubmit` + `ring_note_submit`, tous les
`PS3BASE_WGPU_CHUNK_DRAWS` draws) **n'émet que tous les
`PS3BASE_FINISH_EVERY` chunks de la trame courante** ; les autres
frontières de chunk ne font que noter la frontière et l'encodeur
traverse (même encodeur, draws suivants dedans, aucun write entre deux
submits — `stageu_flush` reste fourni avant le Finish émettant).
Le **Finish de trame (`present_frame`) émet toujours** et le compteur
de chunks en cours de trame repart à zéro : la liste de commandes ne
grandit donc que d'au plus `(E−1)` chunks par trame.

- `PS3BASE_FINISH_EVERY=1` (défaut, absent ou invalide → 1) =
  **historique exact** (chaque frontière de chunk émet) : kill-switch
  sans rebuild. Valeur lue paresseusement au premier draw
  (fonction-locale statique, comme `ledger_probe_on` : l'environnement
  UWP peut être posé après le chargement de la DLL).
- **Jeton de ring** (correctif `69491d4d` du rejeté, borné à `E>1`) :
  quand une frontière de chunk est sautée, un ring retiré (wrap
  intra-trame ou `release_frame_buffers`) peut n'avoir aucun numéro de
  soumission (`ring_cur_submit==0`) alors qu'il est encore lu par
  l'encodeur ouvert ; il reçoit le jeton `~0ull` (jamais repris), relevé
  au submit suivant par `ring_note_submit` ; `ring_take_pooled` ne
  reprend que les numéros réels `1..done`. À `E=1`, aucun jeton
  `0`/`~0ull` n'est posé (`ring_cur_submit != 0` toujours après le
  premier submit) : historique exact. Écart borné documenté : un slot
  `0` éventuel n'est plus recyclé (création d'un ring neuf, aucun effet
  de rendu).
- **Polls aux frontières de lecture** gardés `E>1` (readback, read,
  shutdown) : un poll non bloquant avant d'attendre la map — les chunks
  sautés n'avancent plus les callbacks de fence entre deux lectures.
  À `E=1`, aucun poll ajouté (kill-switch exact).
- **Compteurs par fenêtre de 60 frames** (depuis `present_frame`) :
  `finishgate-nth: chunks=N fin=K every=E queue_proxy=Q inflight_max=I`,
  où `queue_proxy = submits_issued − submits_done` (submits sans fence
  terminée, pression de file lisible sans sonde driver ;
  `inflight_max` = pic de la fenêtre relevé à chaque `ring_note_submit`).
  Les submits capture (compteur distinct) ne sont pas comptés ici —
  proxy, pas le compte driver exact.

Aucun saut de trame, aucun changement de rendu : seules les frontières
de chunk intermédiaires sont fusionnées dans l'encodeur ouvert.

## Balayage 1 → 2 → 4 → 8 sur une seule DLL

**Une seule DLL, zéro rebuild** : poser `PS3BASE_FINISH_EVERY` avant le
premier draw (env UWP) et relancer. Ordre imposé :

| Étape | `PS3BASE_FINISH_EVERY` | Attendu (mécanisme) |
|---|---|---|
| 0 | `1` (ou absent) | Historique exact : base de comparaison, `fin ≈ chunks` par fenêtre |
| 1 | `2` | Moitié des Finish de chunk supprimés ; liste ≤ 2 chunks/trame |
| 2 | `4` | Quart des Finish de chunk ; liste ≤ 4 chunks/trame |
| 3 | `8` | Huitième des Finish de chunk ; liste ≤ 8 chunks/trame |

Lire à chaque étape la ligne `finishgate-nth:` (chunks, fin, every,
queue_proxy, inflight_max) : `fin/chunks` doit suivre `≈ 1/E` (aux
fins de trame près). Toute dérive (`fin` qui ne baisse pas) = le gate
n'est pas la borne active (chunk absent, env posé trop tard).

**Point d'arrêt si la file sature** : dès que `queue_proxy` /
`inflight_max` croît nettement d'une étape à la suivante (submits en
vol qui s'accumulent, fences qui ne se terminent plus entre les
lectures) **ou** que les critères ci-dessous se dégradent, **s'arrêter
à l'étape précédente** et ne pas monter à `8` : la borne utile est
celle juste avant la saturation. Le rejeté (skip complet) valait
`+4,06 ms/image`, `spikes +81 %` avec l'hypothèse « la file de
commandes grossit » : si `E=2` reproduit déjà l'essentiel de cette
dégradation, le compromis borné n'existe pas et l'étape `1` (historique)
suffit — c'est un résultat, pas un échec du balayage.

## Critère de jugement

**Primaire (file / spikes)** :

- `waits50` (images ≥ 50 ms) **en baisse ou stable** vs l'étape `1` ;
- `wait_ms_max` **en baisse ou stable** ;
- **gap** médian et **spikes/min** en baisse ou stables ;
- p99.9 des gaps en baisse ou stable.

**Secondaire (pression)** : `queue_proxy` / `inflight_max` par fenêtre
de 60 frames — s'ils montent avec `E` pendant que les spikes montent,
la file sature : **stop à l'étape précédente** (voir balayage).
`fin/chunks` doit valider `≈ 1/E` à chaque étape.

**Non-critères** : FPS moyen jamais juge seul ; aucun run n'est attendu
dans ce ticket (build seul).

## Risque connu

- `E≥2` reproduit borné le mécanisme du rejeté (liste plus longue →
  enregistrement par draw plus coûteux, file qui grossit) : c'est
  exactement ce que le balayage mesure. Le jeton `~0ull` évite le
  recyclage d'un ring encore lu (correctif du rejeté), les polls de
  lecture (`E>1`) gardent les fences avancées entre lectures.
- Chunk réel en prod : `uwp_entry` pose `PS3BASE_WGPU_CHUNK_DRAWS=400`
  (chemin jeu) ou `800` (autre chemin) — le nombre de chunks/trame
  dépend du chemin réellement pris ; le lire dans le log de session
  avant d'interpréter `fin/chunks`.
- `queue_proxy` est un proxy (`submits_issued − submits_done` des
  submits chunk/trame, hors capture) : une hausse franche est un
  signal, pas une métrologie driver exacte.

## Provenance / état de branche

- Base `76ae9448` (= `c36ba73b`, « base qui marche »).
- Rejeté `perf/finishgate` (`c4329807`, skip complet) : `+4,06 ms/image`,
  spikes `+81 %` — hypothèse « la file de commandes grossit » que cette
  variante teste en borné. Correctif ring `69491d4d` repris en borné
  (`E>1` seulement), machinery hist/live du rejeté **non portée**.
- Diff vs base : `runtime/src/gpu/wgpu_backend.cpp` seul (+150/−5).
  Commit candidat `1e8e5153` (`perf/finishgate-nth`).
- `docs/progress.md` non touché (build seul, pas de run : critère non
  vert).
