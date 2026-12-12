# Bras A surchargé (override) — `p99 A vs B`

`p99` n'existe que si les deux bras portent l'histogramme par image
(frames-hist) : A doit donc être `c36ba73b + sonde` (ex. frames-hist-2155),
pas la référence nue. `A_SRC=local:<chemin>|smb:<chemin NAS>` + `A_MD5`,
`A_SIZE` (requis si `smb:`) et `EXPECT_A_ID` surchargent le bras A avec
les mêmes contrôles que B : md5 scellé relu en flux avant déploiement,
build-id vérifié en manche, refus si incohérent (A et B confondus,
md5 faux, expect faux). Sans override : A = c36ba73b, inchangé.

**Invariant** : la restauration reste toujours la référence locale
c36ba73b (`REF_DLL/REF_MD5/REF_SIZE`), trap EXIT et restauration par
manche compris, quel que soit le bras A. Porte d'entrée = référence.
Le verdict rappelle `bras_A` (source/md5/build-id attendu) et refuse
si A et B partagent le même build-id (sauf témoin `--aa`, lui figé).
