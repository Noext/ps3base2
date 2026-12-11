# R&C 2 : l'AOT SPU est complet en jeu (2026-12-11)

Run de contrôle `rc2rec3` : binaire AOT-2 (4 819 blocs, md5 c60946f9…), scénario
habituel, `GOWA_SPU_JOBS=1` et `GOWA_SPU_COLLECT=run_3.bin`, pause refermée à
t=194 s, niveau atteint vers t=235 s.

Fenêtres `spujob: interpreted` en jeu, toutes les 10 s :

    t=591,3  0,00 % de 1 305 348 240 insns
    t=601,3  0,00 % de 1 248 522 512 insns
    t=611,3  0,00 % de 1 290 141 637 insns
    t=621,3  0,00 % de 1 366 622 467 insns

La capture `run_3.bin` ne fait que **1 972 octets** (~15 blocs), contre 97 028 o
(1 643 blocs) pour la passe 2 : ce sont des variantes de démarrage, pas le code
du niveau.

Conclusion : l'AOT-2 couvre **tout** le code SPU exécuté en jeu. Une troisième
passe n'apporterait rien ; le levier SPU restant est la qualité du code généré
(dispatch, registres, mémoire), pas la couverture.
