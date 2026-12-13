# GROVE-EXE-PREFLIGHT — md5 de `Grove.exe` avant/après chaque session

**Règle.** Avant la première manche, après la dernière et dans le `trap EXIT`,
relire `gta-unif/Grove.exe` en flux : md5 `8014db23349261421a3bf6720441d8f1`
(295 424 o), même preuve que pour la DLL. Écart, fichier illisible ou
`GROVE-DIRTY.txt` présent ⇒ écrire `gta-unif/GROVE-DIRTY.txt`, sortir en `3`,
ne rien lancer. `dll-preflight.py --share <gta-unif> [--grove-md5 …]` refuse
de même (exit 1) ; sans option, comportement inchangé.

**Portée.** `gta-unif` seul (paquet `local.privategrove.unif`). Interdits,
jamais touchés : `lego-unif` et le paquet GTA 0.8.282
`local.privategrove.shell`.

**Nettoyage dirty.** 1) Ne lancer aucune session. 2) Restaurer l'origine hors
partage (md5 prouvé égal à la référence), relire en flux jusqu'à conformité.
3) Supprimer alors seulement `GROVE-DIRTY.txt`, à la main, et journaliser.

**Presentmode.** `--presentmode` explicite (désactivé par défaut,
`gta-unif` seul) : coquille candidate `fa0ce0c4…` déployée après préflight
officiel, restaurée et prouvée en fin de session / trap.
