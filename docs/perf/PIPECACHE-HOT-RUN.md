# PIPECACHE-HOT-RUN — session décisive (docs seul, aucun run)

`PIPECACHE-VERDICT2.md` : B1 froid (`loaded=0, created=110, hits=0`), aucun
`SLOWCREATE` en fenêtre dans les quatre manches — levier non mesuré. Cette
session est l'unique décisive ; pré-enregistrement avant tout contact console.

## Séquence (≤16 min, une prise de verrou)

1. **Boot B chaud jeté** (`xbox-two-boot-session.sh --purge-first-only`) :
   purge prouvée, remplissage du cache, arrêt sans purge. Vérification :
   boot2 `loaded≥100` (`PIPECACHE-PERSISTENCE.md`).
2. **ABBA sans purge pipecache** (`xbox-fair-ab-session.sh --order ABBA
   --probe frames-hist --match-draws 10`, `WALK_SCHED=ly-@0.20:62`,
   `BUDGET=960`) : A témoin et B chauds tous deux. Le `fair-ab` purge
   `shader_cache/pipeplan` à chaque manche, jamais `LocalState/pipecache`
   (l.1056) — cache intact entre manches et entre boot jeté et ABBA.

## DLL

`pipecache-prod-0658`, md5 `8ebeba26278f4356a641a6956686ceda` — réutilisable,
`xbox-nas-verify` d'abord (relu en flux). A = `frames-hist-2155` (`95c30d24…`).

## Validité (pré-enregistrée, sinon non-verdict)

- B : `hits≥100, created≤5` ; A/B2 divergent exclu au gate ±2 %.
- `draws/flip` B vs A à ±2 % (apparié ±10 % : `xbox-vb-dist --match-draws 10`).
- Fenêtre `ly-` exploitable (`xbox-window-check` : `exploitable=true`).
- **`SLOWCREATE>0` en fenêtre côté A** — sinon question vide, dossier clos.

## Critère

- Δgap apparié @draws ±10 % IC95<0 **et** Δ≥3 vb<0 → **levier**.
- IC incluant 0, substrat prouvé → **nul définitif**.
- Pas de substrat (SLOWCREATE A = 0) → **n'est pas un verdict** : documenter.

## Commandes exactes

```sh
python3 scripts/xbox-nas-verify.py pipecache-prod-0658
CAND_MD5=8ebeba26278f4356a641a6956686ceda scripts/xbox-two-boot-session.sh --purge-first-only --probe frames-hist smb:_candidates/gta/pipecache-prod-0658.dll pipecache-prod-0658-warmer
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2155.dll' A_MD5=95c30d24be91d190ac6776d48f3ab249 A_SIZE=63591936 EXPECT_A_ID=frames-hist-2155 B_MD5=8ebeba26278f4356a641a6956686ceda EXPECT_B_ID=pipecache-prod-0658 BUDGET=960 WALK_SCHED='ly-@0.20:62' ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA --match-draws 10 smb:_candidates/gta/pipecache-prod-0658.dll pipecache-prod-0658-hot
python3 scripts/xbox-window-check.py <session> && python3 scripts/xbox-vb-dist.py --match-draws 10 <session>
```

## Durée

ABBA ≤16 min (budget 960 s ; session 0016 = 13 min 07 s). NE LANCER QUE SUR
AUTORISATION DU SUPERVISEUR.
