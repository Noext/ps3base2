# PRESENTMODE-DEPLOY — déploiement manuel sûr de presentmode-0012 (DLL + coquille)

Vérifié le 2026-12-13, md5 relus en flux sur `//192.168.100.100/xbox-dev` :
`_candidates/gta/presentmode-0012.dll` = `fb2680f6cc7b189468cdcc0a5f836bde`
(67 834 391 o, JSON conforme) ; `_candidates/gta/Grove-presentmode-0012.exe` =
`fa0ce0c4def14dcd971fc8a228b050e7` (296 960 o, JSON conforme) ;
`gta-unif/Grove.exe` d'origine = `8014db23349261421a3bf6720441d8f1` (295 424 o) ;
`gta-unif/ps3base_uwp.dll` = `c36ba73beeb2ce327c031a3249c4a6ff` (référence).
Fiche variante : `docs/perf/VARIANT-PRESENTMODE.md` (66cd04f7).

## Ce qui doit être déployé — les DEUX artefacts

Le levier vivant sur console est dans la **coquille** `panel_dx.cpp`
compilée dans `Grove.exe` (Present1/SyncInterval/BufferCount). Le chemin
wgpu de la DLL est inerte sur console (`preinit` désactivé, surface wgpu
jamais créée). Donc :

- `Grove-presentmode-0012.exe` → `gta-unif/Grove.exe` (racine du partage) :
  **obligatoire**, c'est lui qui porte le levier.
- `presentmode-0012.dll` → `gta-unif/ps3base_uwp.dll` : **obligatoire aussi**
  pour être fidèle au couple livré (settings `present_mode`/
  `present_images` + logs) ; seule, l'EXE suffit au levier, mais tester
  l'ancienne DLL avec la nouvelle coquille n'est pas le couple scellé.

## Pourquoi les scripts existants ne suffisent pas

`xbox-fair-ab-session.sh`, `xbox-live-ab-session.sh`,
`xbox-bindlayout-transfer.sh` (`/root/Dev/ps3/xbox-proof/scripts/`) et
`candidate-put.sh` (`/root/Dev/ps3/`) ne déploient **que** une DLL vers
`ps3base_uwp.dll`, avec restauration `c36ba73b` prouvée. Aucun ne touche
`Grove.exe`. Pour déployer l'EXE sans casser la restauration, il faut
exactement, en plus :

1. **Constantes figées** : `EXE_REF_MD5=8014db23…` / `EXE_REF_SIZE=295424`
   (origine) et `EXE_MD5=fa0ce0c4…` / `EXE_SIZE=296960` (candidate),
   à côté de `REF_MD5`/`REF_SIZE`.
2. **Sauvegarde de l'origine AVANT tout put** : `get Grove.exe` en flux
   vers un artefact durable hors `/tmp` (ex. `/root/Dev/ps3/artifacts/gta/
   Grove.exe.orig-8014db23`) — 295 Ko seulement, mais jamais dans `/tmp`
   par discipline ; md5 relu en flux = `EXE_REF_MD5`, sinon **refus**.
3. **Déploiement EXE** : `smbclient -D / -c "get _candidates/gta/
   Grove-presentmode-0012.exe /dev/stdout" | smbclient -D gta-unif
   -c "put /dev/stdin Grove.exe"`, puis relecture md5 en flux =
   `EXE_MD5` — refus (et restauration EXE immédiate) sinon.
4. **Restauration étendue** : `restore_ref()` doit restaurer **les deux**
   fichiers (`ps3base_uwp.dll` → c36ba73b **et** `Grove.exe` → origine)
   et prouver les deux md5 relus en flux ; code 3 si l'un n'est pas prouvé.
   Le trap EXIT doit couvrir l'EXE dès que `EXE_TOUCHED=1`.
5. **Porte d'entrée** : avant toute prise de verrou, exiger
   `Grove.exe` = `8014db23…` **et** DLL = `c36ba73b…` (voir § risque).

Tant que ces ajouts ne sont pas dans le script, le déploiement ci-dessous
est **manuel**, et la session doit partir d'un partage déjà déployé
(bras B = candidate, bras A = référence — mais A tournera alors avec la
coquille presentmode… voir § session).

## Procédure manuelle sûre (flux seuls, aucun fichier > 50 Mo sur noext)

```bash
AUTH=/root/.config/xbox-smb-rw.auth; SHARE=//192.168.100.100/xbox-dev

# 0. État de départ exigé (les deux md5 relus en flux) :
smbclient -E -A $AUTH $SHARE -D gta-unif -c "get Grove.exe /dev/stdout" 2>/dev/null | md5sum
#   -> 8014db23349261421a3bf6720441d8f1  (295424 o)
smbclient -A $AUTH $SHARE -D gta-unif -Tc - ps3base_uwp.dll 2>/dev/null | tar -xOf - | md5sum
#   -> c36ba73beeb2ce327c031a3249c4a6ff

# 1. Sauvegarde de Grove.exe d'origine (295 Ko, artefact durable) :
smbclient -E -A $AUTH $SHARE -D gta-unif -c "get Grove.exe /dev/stdout" 2>/dev/null \
  > /root/Dev/ps3/artifacts/gta/Grove.exe.orig-8014db23
md5sum /root/Dev/ps3/artifacts/gta/Grove.exe.orig-8014db23   # = 8014db23… sinon STOP

# 2. Déploiement du couple (NAS -> partage, en flux) :
smbclient -E -A $AUTH $SHARE -D / -c "get _candidates/gta/Grove-presentmode-0012.exe /dev/stdout" 2>/dev/null \
  | smbclient -A $AUTH $SHARE -D gta-unif -c "put /dev/stdin Grove.exe"
smbclient -E -A $AUTH $SHARE -D / -c "get _candidates/gta/presentmode-0012.dll /dev/stdout" 2>/dev/null \
  | smbclient -A $AUTH $SHARE -D gta-unif -c "put /dev/stdin ps3base_uwp.dll"

# 3. Vérification md5 après copie (relus en flux, les deux) :
smbclient -E -A $AUTH $SHARE -D gta-unif -c "get Grove.exe /dev/stdout" 2>/dev/null | md5sum
#   -> fa0ce0c4def14dcd971fc8a228b050e7  (296960 o)
smbclient -A $AUTH $SHARE -D gta-unif -Tc - ps3base_uwp.dll 2>/dev/null | tar -xOf - | md5sum
#   -> fb2680f6cc7b189468cdcc0a5f836bde
```

Si un md5 ne matche pas : restaurer immédiatement (§ restauration) et ne
pas lancer de session.

## Restauration (prouvée, les deux fichiers)

```bash
# DLL -> référence c36ba73b (procédure existante des scripts) :
smbclient -A $AUTH $SHARE -D gta-unif -c "put /root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll ps3base_uwp.dll"
# EXE -> origine sauvegardée à l'étape 1 :
smbclient -A $AUTH $SHARE -D gta-unif -c "put /root/Dev/ps3/artifacts/gta/Grove.exe.orig-8014db23 Grove.exe"
# Preuve : relire les deux md5 en flux (mêmes commandes qu'en 0) :
#   Grove.exe = 8014db23349261421a3bf6720441d8f1 ; DLL = c36ba73beeb2ce327c031a3249c4a6ff
```

Sans ces deux preuves, **aucune** session suivante n'est valide.

## Session (une fois le déploiement fait, sur autorisation explicite)

Avertissement : `xbox-fair-ab-session.sh` restaurera la DLL `c36ba73b`
après chaque manche mais **laissera la coquille presentmode en place** —
le bras A tournera donc avec la coquille candidate. Pour un A/B honnête
sur le seul levier coquille, il faut d'abord implémenter les ajouts du
§ scripts (restauration EXE par manche). En attendant, la session utile
est un **run unique** du couple déployé, comparé aux références connues :

```bash
ps3base2/scripts/xbox-fair-ab-session.sh \
  smb:_candidates/gta/presentmode-0012.dll presentmode-session \
  # B_MD5=fb2680f6cc7b189468cdcc0a5f836bde B_SIZE=67834391 EXPECT_B_ID=presentmode-0012
```

Captures **obligatoires** t0/t30/t60 (risque tearing avec Immediate +
verdict de fidélité), fenêtre de marche 60 s (`ly-@0.20:62`).

**Critère** : images ≥ 50 ms/min en baisse **et** p99 en baisse vs
référence `c36ba73b` ; aucune image ≥ 50 ms attribuable à une
compilation ; tearing absent aux captures. Kill-switch de repli :
`PS3BASE_PRESENT_MODE=0` (chemin historique exact).

## Risque — contamination par une coquille non restaurée

Si `Grove-presentmode-0012.exe` reste en `gta-unif/Grove.exe`, **toutes**
les sessions suivantes (`xbox-fair-ab-session.sh`, live, two-boot…)
tournent avec le levier presentmode actif dans le bras de référence :
les A/B sont contaminés en silence, car aucun script ne vérifie l'EXE
(actuellement seul le md5 de la DLL est relu).

**Vérification automatique proposée** (porte d'entrée de chaque script de
session, avant prise de verrou, exit 2 si non conforme) :

```bash
exe_now=$(smbclient -E -A "$AUTH" "$SHARE" -D gta-unif \
  -c "get Grove.exe /dev/stdout" 2>/dev/null | md5sum | cut -d' ' -f1)
[ "$exe_now" = "8014db23349261421a3bf6720441d8f1" ] \
  || { echo "REFUS: Grove.exe du partage md5=$exe_now != origine 8014db23… — restaurer avant toute session" >&2; exit 2; }
```

À appliquer aussi au contrôle de fin de session (trap cleanup) : restaurer
l'EXE d'origine et prouver son md5, comme pour la DLL.
