# Audit de conformité — `fs` (LV2 `sys_fs_*`)

> **Mis a jour le 2026-12-11** : les ecarts 4 (`sys_fs_chmod`), 5 et 6
> (`sys_fs_utime`) et 29 (821/822 `block_size`) sont corriges par `deb43d5d` :
> chmod ne rend plus `CELL_EACCES` sur un refus d'hote, utime passe les deux
> champs, et 821/822 sont definis dans `runtime/src/lv2/fs.cpp:708-735`. Les
> autres lignes (17 `access`, 18 `disk_free`, 31 les 14 numeros non ecrits)
> restent ouvertes. A signaler : `syscall_table.h:425-426` porte encore le
> drapeau `0` pour 821/822 alors que `LV2_SYSCALL(821/822)` est enregistre — la
> table de specification est en retard, pas le code.
> Source : `runtime/src/lv2/fs.cpp:482-560,699-735`, commit `deb43d5d`.

Fiche : `docs/conformite/scan/fs.json`
Nous : `runtime/src/lv2/fs.cpp` (753 lignes), `runtime/src/lv2/syscall_table.h:402-446`,
`tests/fs_fcntl_e0000017.cpp`
Périmètre : 23 handlers `sys_fs_*` écrits (800 n'est pas écrit) contre 45 numéros
déclarés au tableau et 54 corps réels côté RPCS3. Rôle auditeur : aucun code
modifié, aucun build, aucun test lancé.

Classes, au sens de la consigne : **(a)** nous refusons ce que la console
accepte ; **(b)** nous acceptons en mentant (`CELL_OK` sans effet) ; **(c)** nous
écrivons mal. La gravité est portée par les cinq premiers cas.

## Lecture préalable : la fiche décrit du HLE, nous exécutons du LLE

La fiche inventorie les 82 exports de `sys_fs` **côté `cellFs`** (le HLE de
RPCS3) et compte 28 `UNIMPLEMENTED_FUNC` sur cette couche. Ce décompte ne
s'applique pas à nous : `cellFs` vient de la bibliothèque Sony levée, donc le
vrai `libfs` firmware appelle directement les appels système `sys_fs_*`. Le
périmètre de conformité est donc **le tableau `syscall_table.h`**, pas la liste
des 82 exports. Deux conséquences mesurables :

- `sys_fs_open/read/write/close/lseek/fstat/stat/opendir/readdir/closedir/
  mkdir/rmdir/unlink/rename/chmod/utime/truncate/ftruncate/fsync/fcntl/
  disk_free` sont la surface qui compte, et c'est là que se trouvent les écarts ;
- les 28 stubs `cellFs` de la fiche (`cellFsAccess`, `cellFsFcntl`,
  `cellFsTruncate2`, `cellFsSetAttribute`…) cachent un second problème, réel
  celui-là : `sys_fs_access` (816) est marqué **implémenté** chez nous alors que
  son corps rend `CELL_OK` sans rien faire, et `sys_fs_get_block_size` (822),
  dont dépend `cellFsGetFreeSize`, est marqué **non implémenté** alors que nous
  prétendons connaître la taille de bloc dans le fcntl `0xC0000002`.

## Écarts

| # | Fonction | Nous (ligne) | Fiche | Écart | Classe | Correctif |
|---|---|---|---|---|---|---|
| 1 | `sys_fs_fcntl` (défaut) | 747-749 | Le fcntl est le canal de tous les ops non listés ; un op non traité doit se lire comme non traité | Tout op inconnu rend `CELL_OK` après un `LOG_DEBUG` invisible ; le corps de la structure appelante garde son `out_code` d'avant l'appel | (b) | Rendre `CELL_ENOSYS` en nommant l'op au niveau warning, et n'implémenter que les ops dont les offsets sont vérifiés. |
| 2 | `sys_fs_fcntl` `0x80000009` | absent (tombe en 747) | `extra.cellFsSdataOpenByFd` : `*sdata_fd` reçoit `out_fd` au succès, `-1` d'abord | `cellFsSdataOpenByFd` pose `-1`, appelle le fcntl, reçoit `CELL_OK` et rend `-1` : le titre ouvre un descripteur inexistant | (b) | Implémenter l'op (arg `{0x180,0x10}`, size `0x40`, `out_fd`) ou rendre `CELL_ENOSYS`. |
| 3 | `sys_fs_rename` | 502 | `extra.cellFsRename` : délègue à `sys_fs_rename(from,to)` ; `rename` remplace la destination | `if (fsys::exists(h2)) return CELL_EEXIST;` : le renommage vers un nom existant échoue là où la console remplace | (a) | Supprimer le test et laisser `fsys::rename` écraser (cas typique : `.tmp` → nom final d'une installation). |
| 4 | `sys_fs_chmod` | 461-464 | `AGENTS.md` nomme ce cas : la console ignore le refus de l'hôte | Refus de l'hôte → `CELL_EACCES` ; le titre croit le mode refusé et s'arrête | (a) | Journaliser le refus et rendre `CELL_OK`. |
| 5 | `sys_fs_utime` | 443-446 | idem : `sys_fs_utime` n'échoue pas sur un refus d'horodatage | Refus de l'hôte → `CELL_EIO` | (a) | Journaliser et rendre `CELL_OK`. |
| 6 | `sys_fs_utime` | 447 | `extra.cellFsUtime` : `CellFsUtimbuf` = `actime` **puis** `modtime`, les deux écrits par l'appelant | `actime` est lu puis jeté (`(void)actime`) ; seul `last_write_time` est appliqué | (c) | Appliquer les deux champs, ou documenter que l'atime est ignoré. |
| 7 | `sys_fs_open` (montage ro) | 221-225 | `open` en écriture sur `/dev_bdvd` rend `CELL_EROFS` | Les bits `O_ACCMODE|O_TRUNC|O_CREAT|O_APPEND` sont **effacés** et l'appel rend `CELL_OK` en lecture seule : le titre croit avoir ouvert en écriture | (b) | Rendre `CELL_EROFS` dès que `acc != 0` ou `O_TRUNC/O_CREAT` sur un montage ro. |
| 8 | `sys_fs_open` (pointeur de sortie) | 252 | `extra.cellFsOpen` : `fd` nul → `CELL_EFAULT` | `vm::write32(out, id)` sans contrôle : `out == 0` écrit à l'adresse invitée 0 | (c) | Rendre `CELL_EFAULT` avant `alloc_fd`. |
| 9 | `sys_fs_open` (args 3 et 4) | 170, 186 | `extra.cellFsOpen` : `arg`/`size` passés tels quels (extension de fichier virtuel, type `0x180`) | Les deux derniers arguments sont ignorés ; le chemin virtuel n'est jamais construit | (c) | Lire `ctx[3]`/`ctx[4]` et les transmettre au VFS. |
| 10 | `alloc_fd` (plage) | 97 | `extra.cellFsGetDirectoryEntries` : `fd-3 > 252` → valide jusqu'à **255** | Boucle `i < 255` : le descripteur 255 n'est jamais distribué | (a) | `i <= 255`. |
| 11 | `sys_fs_read` (`n == 0`) | 273 | Une lecture de 0 octet sur un descripteur de répertoire rend `CELL_EBADF` | `n ? do_read(...) : CELL_OK` court-circuite le contrôle de `do_read` : `CELL_OK` sur un répertoire | (c) | Appeler `do_read` aussi pour `n == 0`. |
| 12 | `do_read` (erreur hôte) | 146 | Une erreur de lecture se lit comme une erreur, pas comme une fin de fichier | `fread` court sans test de `ferror` → `CELL_OK` + `got` partiel : une EIO hôte devient une fin de fichier silencieuse | (b) | Tester `ferror(fd.f)` et rendre `CELL_EIO`. |
| 13 | `do_read` (tampon) | 145 | Pointeur invité invalide → `CELL_EFAULT` (fiche muette sur le détail) | `vm::host_write(buf, n)` puis `fread` sur `n` arbitraire, sans validation de plage | (c) | Valider `buf`/`n` contre la mémoire invitée avant d'écrire. |
| 14 | `do_write` (`fwrite` court) | 164 | Écriture partielle : `nwrite` partiel, disque plein : erreur | `CELL_OK` avec `put` tronqué, aucune remontée de `ferror`/`ENOSPC` | (b) | Si `ferror` ou `put < n` sur erreur hôte, rendre `CELL_ENOSPC`/`CELL_EIO`. |
| 15 | `sys_fs_close` | 327 | `close` rend l'échec de vidage (le `ENOSPC` d'un tampon non écrit) | Retour de `fclose` ignoré → `CELL_OK` avec des octets perdus | (b) | Rendre `CELL_EIO` (ou `ENOSPC`) quand `fclose` échoue. |
| 16 | `sys_fs_fsync`/`fdatasync` | 549-561 | `fsync` garantit l'écriture sur le support | `fflush` seulement, `CELL_OK` | (b) | Appeler `fsync(_fileno(f))` et remonter l'erreur. |
| 17 | `sys_fs_access` | 530-532 | La console vérifie existence et mode d'accès ; `cellFsAccess` est un stub RPCS3 mais le LV2 est réel | `return CELL_OK;` — aucun chemin lu, aucune existence vérifiée, même sur un pointeur nul | (b) | Résoudre le chemin, tester l'existence et le mode, rendre `ENOENT`/`EACCES`. |
| 18 | `sys_fs_disk_free` | 581-589 | Espace libre du montage ; un chemin non monté n'est pas un succès ; `extra.cellFsGetFreeSize` remonte l'échec | Constante `(40 Gio)-512` pour tout chemin valide syntaxiquement, montage jamais vérifié | (b) | Valider le montage et lire l'espace réel (`fs::space`) ; `CELL_ENOTMOUNTED` sinon. |
| 19 | `sys_fs_fcntl` `0xC0000002` | 635-639 | `extra.cellFsGetFreeSize` : `out_block_count`, `out_block_size` remplis par le fcntl | `0` en `+0x18`, `4096` en `+0x1C`, compte constant en `+0x20` : l'ordre des champs n'est pas vérifié et le montage est ignoré | (c) | Vérifier les offsets de `lv2_file_c0000002` et remplir depuis le montage. |
| 20 | `sys_fs_fcntl` `0xE0000012` | 726-745 | `extra.cellFsGetDirectoryEntries` : jusqu'à `max` entrées écrites, `*data_count` = nombre écrit | **Une seule entrée par appel**, le reste zéro-rempli, `*data_count = 1` : un titre qui s'arrête quand `n < max` perd toutes les entrées suivantes | (c) | Boucler sur `fd->dir_pos` jusqu'à `max`, stride `0x138`. |
| 21 | `sys_fs_fcntl` `0x80000004` | 614-617 | L'op rend un descripteur exploitable | Écrit `0` (descripteur jamais distribué par `alloc_fd`, qui commence à 3) | (b) | Rendre un vrai descripteur ou `CELL_ENOSYS`. |
| 22 | `sys_fs_fcntl` `0xC0000008` | 657-659 | Op non documenté dans la fiche | Écrit `0` en `+0x20` et rend `CELL_OK` | (b) | `CELL_ENOSYS` tant que la sémantique n'est pas écrite. |
| 23 | `write_stat` (mode) | 114 | Le mode vient du fichier : `mkdir(path, 0700)` doit se relire `0700` | `0100666` / `040777` codés en dur, permissions hôte ignorées | (c) | Construire le mode depuis `st_mode` de l'hôte (et le mode demandé à la création). |
| 24 | `write_stat`/`sys_fs_stat` (pointeur) | 404, 480 | `extra.cellFsStat` : `sb` nul → `CELL_EFAULT` | `write_stat(u32arg(ctx,1), ...)` sans contrôle : `sb == 0` écrit à l'adresse 0 | (c) | Rendre `CELL_EFAULT` si `sb == 0`, dans `stat` et `fstat`. |
| 25 | `host_stat` (errno) | 128 | `stat` distingue `ENOENT`, `ENOTDIR`, `EACCES`, `ELOOP` | Toute erreur hôte devient `CELL_ENOENT` | (c) | Mapper `errno` sur les `CELL_E*`. |
| 26 | `sys_fs_fstat` | 473 | `fstat` travaille sur le descripteur | `host_stat(fd->host)` : après un `rename`/`unlink`, rend `CELL_EIO` là où le descripteur existe encore | (c) | `fstat(_fileno(fd->f))` quand `fd->f` existe. |
| 27 | `sys_fs_truncate`/`ftruncate` | 570, 578 | `ENOENT`/`EACCES`/`ENOSPC` distincts | Tout échec → `CELL_EIO` | (c) | Mapper `errno`. |
| 28 | `sys_fs_opendir`/`readdir` | 342-353, 366 | `extra.cellFsReaddir` : ordre du système de fichiers, `d_type`/`d_name` remplis | Tri alphabétique imposé, `mtime` toujours 0, `size` 0 pour un répertoire | (c) | Garder l'ordre de l'itérateur et remplir `mtime`/`size`. |
| 29 | `sys_fs_get_block_size`/`fget_block_size` | table 423-424 | `cellFsGetBlockSize`/`FGetBlockSize` sont réels (`MFF_PERFECT`) et `cellFsGetFreeSize` en dépend | Déclarés non implémentés, alors que `block_size()` (67-74) et le fcntl `0xC0000002` prétendent déjà connaître `4096` | (a) | Implémenter 821/822 depuis `block_size()`. |
| 30 | `sys_fs_test` | table 402 | `extra.cellFsGetPath` : passe par `sys_fs_test(6, fd, out, 0x420)` | Non implémenté : `cellFsGetPath` ne peut pas fonctionner | (a) | Implémenter au moins le `cmd 6` (nom du fichier d'un fd). |
| 31 | `sys_fs_link`, `symbolic_link`, `chown`, `newfs`, `mount`, `unmount`, `get_mount_info*`, `mapped_allocate/free`, `lsn_*`, `acl_*`, `truncate2` | table 412, 425-446 | La console les implémente tous | Déclarés non implémentés (flag 0) ; le refus est honnête, mais `cellFsSetAttribute`/`cellFsTruncate2` (fiche `stubs`) sont atteignables par un installateur | (a) | Laisser le refus explicite ; priorité à `truncate2` (847) et `mount` (837) le jour où un titre les appelle. |
| 32 | `getdents` | absent de la table | La fiche ne nomme pas de `getdents` ; le bulk readdir est `0xE0000012` | Aucun numéro déclaré : un appel direct tombe hors spec | (à vérifier) | Vérifier le numéro dans la spec avant d'ajouter quoi que ce soit. |
| 33 | `is_ro` | 63 | Runtime générique | `/dev_hdd0/game/bces01741` codé en dur : un chemin d'un titre particulier dans le noyau commun | (c) | Déplacer cette règle dans le profil de jeu. |

## Les cinq à corriger d'abord

1. **`sys_fs_fcntl` défaut, ligne 747** — tout op non traité rend `CELL_OK`
   (`0x80000009` en est l'exemple vivant : `cellFsSdataOpenByFd` rend `-1` avec
   un succès). Un `CELL_ENOSYS` nommé vaut mieux qu'un succès muet, et c'est la
   règle « never a fake success » du dépôt. C'est le point le plus large : il
   couvre tous les ops que nous n'avons pas écrits.
2. **`sys_fs_rename`, ligne 502** — `EEXIST` sur une destination existante. Un
   installateur qui écrit `.tmp` puis renomme vers le nom final échoue
   systématiquement ; c'est un refus là où la console remplace.
3. **`sys_fs_fcntl 0xE0000012`, ligne 726** — une seule entrée par appel. Un
   titre qui boucle jusqu'à `*data_count < max` voit un répertoire d'une entrée ;
   les listes de sauvegarde et les installations s'arrêtent sans erreur.
4. **`sys_fs_chmod`, ligne 461** — `CELL_EACCES` sur refus hôte, exactement le
   cas que `AGENTS.md` cite comme déjà payé une fois. Idem `sys_fs_utime`
   ligne 443. La console accepte et continue.
5. **`write_stat`, ligne 114 et 404** — mode codé en dur (`0666`/`0777`) et
   absence de `EFAULT` sur `sb`. Le premier fait échouer un aller-retour
   `mkdir(0700)` → `stat`, le second écrit à l'adresse invitée 0.

## Résumé

Sur 23 handlers écrits : **11 écarts (b)** — nous rendons `CELL_OK` sans effet
(`access`, `disk_free`, `fsync`, `close`, `fcntl` par défaut et deux de ses ops,
`do_read`/`do_write` sur erreur hôte) ; **7 écarts (a)** — nous refusons ce que
la console accepte (`rename`, `chmod`, `utime`, fd 255, `get_block_size`,
`sys_fs_test`, et le groupe `link`/`mount`/`truncate2`) ; **14 écarts (c)** — nous
écrivons mal (mode, `sb`, `out_fd`, `*data_count`, offsets `0xC0000002`, un seul
dirent, args 3/4 d'`open` ignorés), plus un point à vérifier (`getdents`).

Le défaut de conception n'est pas une fonction mais le `default` du fcntl :
c'est lui qui transforme chaque op non écrit en succès, et c'est par lui que
passent `cellFsSdataOpenByFd`, `cellFsGetFreeSize` et `cellFsGetDirectoryEntries`.

Rien de ce qui précède n'a été mesuré sur un titre : ce sont des lectures de
ligne, pas des preuves d'exécution — la fiche fixe le comportement attendu, elle
ne prouve pas que le correctif suffit.
