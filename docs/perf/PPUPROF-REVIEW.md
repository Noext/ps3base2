# Revue ppuprof (DLL 1900)

**Juste.** `enter()` ouvre le corps : on profile l'entrée. Un `g_pair` global
suffit, `enter()` filtrant sur le tid de MainThread
(`guest::current()->name == "main_thread"`, main.cpp:361) ; pas d'écrasement par
les 15 threads. Les échantillons en syscall ne touchent pas l'histogramme ; le
top-N par tas est correct.

**Faux.**
- Instrumenté deux fois : 45 406 `enter` pour 22 703 fonctions → `prev == cur`,
  `pairs=` vide, `entries` doublé, coût ×2.
- `claim()` mutex global à chaque `enter` des threads non-main : 15 threads
  sérialisés.
- Aucun hook de retour : `cur` reste sur le callee ; le temps non lifté est
  imputé à la dernière fonction entrée. Le top 30 mesure la fonction la plus
  profonde, pas le temps propre.
- `in_syscall` = numéro+1, remis à 0 par un syscall imbriqué : la fin du syscall
  externe est comptée « pure » sur un `cur` périmé après un callback invité.
- Bases : top 30 et pairs en % de `g_pure`, syscalls en % du total ; `inv_pure`
  est un pourcentage.

**Test.** 22 703 `enter` avant le run (`grep -c`). Pendant : `samples` > 10 000
(≈480 000 à 1 ms), `top=` et `pairs=` non vides.
