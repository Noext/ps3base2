# FINISHGATE-NTH-SESSION — balayage N=2 puis N=4, une DLL (préparation, aucun run)

Aucun run, aucune console, aucun verrou pour préparer cette session.
Compromis borné du rejeté `finishgate` (skip complet, `FINISHGATE-REJECTED.md`) :
le `Finish` de chunk n'émet que tous les `PS3BASE_FINISH_EVERY` chunks ;
le Finish de trame émet toujours. **Rendu identique par construction** :
aucune image sautée, seules les frontières de chunk intermédiaires sont
fusionnées dans l'encodeur ouvert (mêmes draws, même ordre, `stageu_flush`
toujours avant le Finish émettant) — c'est un levier runtime, jamais le rendu.

## 1. Paquet relu en flux (NAS, aucune copie durable >50 Mo)

| artefact | md5 (flux, revérifié) | taille |
|---|---|---|
| `_candidates/gta/finishgate-nth-0211.dll` | `758a27afe57f311cecc001084221a4b9` ✔ | 63 579 648 o ✔ |
| `_candidates/gta/finishgate-nth-0211.json` | `ea8c60504206058ace8af936a774453c` ✔ | 3 196 o (`.text` `0x039df100`, commit `1e8e5153` sur `76ae9448`) |

Chaînes binaires (comptées en flux, ASCII) :

- `PS3BASE_FINISH_EVERY` ×1 ✔
- `finishgate-nth: chunks=%llu fin=%llu every=%llu queue_proxy=%llu inflight_max=%llu` ×1 ✔
- **`sessionframes` ×0 et `GOWA_FRAMES_HIST` ×0 (ASCII et UTF-16LE)** :
  la sonde histogramme par image n'est **pas** dans ce paquet — **pas de
  p99.9** par `frames.bin` (repli `xbox-mechanism.py` : spikes/max exacts
  depuis les compteurs `>50 ms`/bloc du log, quantiles `n/a`, jamais estimés).
- `waits50`/`wait_ms_max`/`framebudget` ×0 : les buckets littéraux du
  rejeté ne sont pas dans ce paquet non plus. Les critères ci-dessous sont
  donc lus depuis `frames.bin` absent → compteurs log `rsx: flip … >50ms`
  (spikes/min, max) + lignes `finishgate-nth:` (pression de file). Si
  `waits50`/`wait_ms_max` littéraux sont exigés, resceller un paquet
  combiné (nouveau build-id) avant le run ; ne pas attendre ces lignes.

## 2. Bascule N : pas de bascule en vol dans ce paquet

`fgn_every()` (`wgpu_backend.cpp:125-134`) lit `PS3BASE_FINISH_EVERY`
paresseusement au premier draw via une statique fonction-locale :
**lu une fois par processus, jamais relu**. Aucune sentinelle
(`finishgate_off` et consorts), aucun lecteur `env.txt`, aucune pose
`SetEnvironmentVariableW(L"PS3BASE_FINISH_EVERY", …)` dans `uwp_entry`
(qui pose pourtant `PS3BASE_WGPU_CHUNK_DRAWS` 400/800 en dur) : il n'y a
**aucun mécanisme de bascule en vol** dans `finishgate-nth-0211`.

Conséquence : **le balayage N=2 → N=4 dans la même session (un seul
démarrage, deux phases) est impossible avec ce paquet.** Il faut deux
manches avec N différent, une DLL par manche (même md5, zéro rebuild) :
relancer le processus avec `PS3BASE_FINISH_EVERY` posé avant le premier
draw. `xbox-live-ab-session.sh --phases` (sentinelle `finishgate_off`)
ne s'applique pas : ce n'est pas la DLL `*-live`.

### Commande la plus informative possible (2 manches, même prise de verrou)

Manche A — N=2, puis manche B — N=4, dans **une seule** session
`xbox-two-boot-session.sh` (boot1 = N=2, boot2 = N=4 ; déploiement unique
en flux, purge avant boot1 seul, restauration `c36ba73b` prouvée) :

```bash
cd /root/Dev/ps3/moteur/ps3base2
# Prérequis à créer AVANT le run (aucun script ne le pose aujourd'hui) :
#   - env.txt LocalState : PS3BASE_FINISH_EVERY=<2|4> déposé avant chaque boot
#     + lecteur env.txt dans uwp_entry (SetEnvironmentVariableW + _putenv_s),
#     ou pose directe dans ps3base_uwp_main par une rescelle.
#   - sans cela, PS3BASE_FINISH_EVERY reste absent au premier draw ⇒ E=1
#     (historique) aux deux boots : balayage nul, lignes every=1 partout.
CAND_MD5=758a27afe57f311cecc001084221a4b9 \
CAND_SIZE=63579648 \
EXPECT_ID=finishgate-nth-0211 \
BUDGET=960 \
scripts/xbox-two-boot-session.sh --no-purge \
  smb:_candidates/gta/finishgate-nth-0211.dll finishgate-nth-0211
```

- `--no-purge` : le cache pipeline survit entre boot1/boot2 (même DLL,
  même monde) ; entre les deux boots il n'y a jamais de purge.
- `--probe frames-hist` **interdit** : la DLL n'a ni `sessionframes` ni
  `GOWA_FRAMES_HIST` — le pré-contrôle du script refuserait (exit 2).
- Ordre imposé : boot1 N=2, boot2 N=4 (montée en charge lisible dans
  `queue_proxy`/`inflight_max`). N=1 (historique) = référence déjà
  mesurée (`FINISHGATE-REJECTED.md` A = `frames-hist-2332`) ; si un
  témoin N=1 dans la même session est exigé, ajouter un bootmanche
  séparé avec `PS3BASE_FINISH_EVERY` absent (E=1 par défaut).
- **Dry-run d'abord** (preuve d'acceptation, aucun contact) : même
  commande + `--dry-run`, exit 0 attendu, puis autorisation explicite
  du superviseur avant tout run réel.
- Durée : ≤960 s (2× nav ≤120 s + marche 60 s + réserve/restauration).

Si le superviseur exige le balayage en un seul démarrage, la seule voie
est une rescelle `*-live` (sentinelle + relecture par frame, modèle
`finishgate_off` de `perf/finishgate-live`) — nouveau build-id, nouveau
paquet, session `xbox-live-ab-session.sh --phases`. À ne pas improviser
sur `0211`.

## 3. Ce qu'on attend (par manche)

Chunk réel en prod : `PS3BASE_WGPU_CHUNK_DRAWS=400` (chemin jeu) ou `800`.
À ~1058 draws/flip (équité du rejeté), le nombre de chunks/trame est
petit (≈3 à 400, ≈1–2 à 800) : lire `chunks`/`fin` par fenêtre de
60 frames avant d'interpréter `fin/chunks`.

- **N=2** : ~1,3 submit/trame (moitié des Finish de chunk supprimés,
  Finish de trame conservé) — **intermédiaire entre l'historique (N=1,
  `fin ≈ chunks`) et le `finishgate` rejeté (skip complet :
  Δgap +4,06 ms/image, spikes +81 %)**. Si N=2 reproduit déjà
  l'essentiel de cette dégradation, le compromis borné n'existe pas.
- **N=4** : quart des Finish de chunk, liste ≤ 4 chunks/trame
  (`fin/chunks ≈ 1/4` aux fins de trame près) — seulement si N=2 tient.
- `fin/chunks` doit suivre `≈ 1/E` (aux fins de trame près) ; toute
  dérive (`fin` qui ne baisse pas, `every≠E` attendu) = env posé trop
  tard ou chunk absent : manche invalide, pas un résultat.

## 4. Critères (primaire = file/spikes, jamais le fps moyen)

Par manche, dans la fenêtre de marche, **en baisse ou stable vs N=1** :

- `waits50` (images ≥50 ms) — ici : compteur `>50 ms` du log
  (les lignes littérales `waits50` sont absentes du paquet, §1) ;
- `wait_ms_max` — ici : max gap depuis `rsx: flip … >50ms` (exact) ;
- gap médian et **spikes/min** (≥50 ms) ;
- **p99.9 des gaps : `n/a` sans `frames.bin`** (§1) — jamais estimé,
  jamais invoqué comme preuve ; p99/p50 idem.

Secondaire (pression, par fenêtre de 60 frames) :
`finishgate-nth: … queue_proxy=Q inflight_max=I` en hausse franche
d'une manche à l'autre = la file sature.

## 5. Point d'arrêt (stop)

Dès que **`inflight_max` ou `queue_proxy` sature** (hausse nette
N=2→N=4 : submits en vol qui s'accumulent, fences qui ne se terminent
plus entre les lectures) **ou** que waits50/wait_ms_max/gap/spikes/min
se dégradent : **s'arrêter à l'étape précédente et revenir à N=1**
(historique exact, défaut absent/invalide). Si N=2 reproduit déjà
l'essentiel du rejeté (+4,06 ms/image, spikes +81 %), le compromis
borné n'existe pas et N=1 suffit — c'est un résultat, pas un échec du
balayage. Ne pas monter à N=8 dans cette session.

## 6. Règles à rappeler avant tout run

- **Règle de tour** : garde `xbox-turn-guard.sh` (alternance
  lego/gta/forge, `free` obligatoire, aucun bypass) + verrou append-only
  `console.lock` ; `free…(gta…)` avant prise ; ≤16 min ; flux seuls,
  rien >50 Mo sur noext, aucun `http.server`.
- **`finishgate` non borné est rejeté** (skip complet :
  Δgap +4,06 ms IC95 [3,05 ; 5,02], spikes +81 %) : **ne pas le
  réintroduire dans la pile** (ni comme base, ni en combinaison).
  Seule la variante bornée tous-les-N ci-dessus est testable.
- Rendu identique par construction (§ en-tête) : si le rendu diffère,
  ce n'est pas ce mécanisme — manche invalide, à investiguer.
