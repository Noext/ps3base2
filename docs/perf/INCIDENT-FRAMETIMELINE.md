# Incident — `frametimeline.csv` périmé collecté (runs -286066 ×2)

**Preuve.** Runs `run-1797151362040694996-286066` (build `frames-hist-vb2-0838`) et `run-1797151571179648089-286066` (build `mirror-vb2-0902`) : `ps3base.log` différents, mais `frametimeline.csv` identique — 688 037 o, md5 `e43b25ec6d2f3659386df4bcf97ab2d9`. L'artefact ne vient pas de ces runs.

**Cause établie.** `collect_aux_files` (`forge-executor/src/real.rs:594`) copie le premier corps non vide de `\LocalState\session\frametimeline.csv` (chemin fixe), repli SMB. Aucune purge avant `launch`, aucun contrôle mtime/md5 ; `delete_file` (`portal.rs:584`) n'est jamais appelé par le driver. Forge ne pousse jamais la sentinelle `sessionframes` : sans elle le runtime n'ouvre pas le CSV en `"wb"` (`uwp_entry.cpp:495`, `session.cpp:73`) et le fichier d'une session antérieure est collecté. *Hypothèse* : sentinelle absente sur la console pendant ces deux runs.

**Conséquence.** Verdicts interdits sur cet artefact (images distinctes, gaps) ; seul `ps3base.log` fait foi pour ces runs.

**Demande forge.** Purger `\LocalState\session\frametimeline.csv` (+`frames.bin`) avant `launch`, refuser une collecte hors fenêtre du run ou identique au run précédent, et pousser `sessionframes` quand la sonde est requise.
