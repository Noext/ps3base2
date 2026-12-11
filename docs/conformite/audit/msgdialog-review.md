# Revue — `cellMsgDialogOpen2` sans interface (commit 3ce02b2a)

Worktree `/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite`, HEAD de
revue `3ce02b2a` (`cellMsgDialog: le dialogue repond sans interface, reglable et
journalise`). Fichiers lus : `runtime/src/hle/msgdialog.cpp` (336 l.),
`tests/msgdialog_policy.cpp` (145 l.), `runtime/include/runtime/msgdialog.h`,
`runtime/src/hle/cellSysutil.cpp`, `runtime/src/hle/cellPad.cpp`,
`runtime/src/hle/cellGame.cpp`, `runtime/src/hle/cellSaveData.cpp`,
`runtime/src/hle/cellOskDialog.cpp`, `runtime/src/hle/sysutil_hle.h`,
`docs/conformite/decisions/ui-systeme.md`.
Références : `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellMsgDialog.{h,cpp}`,
`refs/rpcs3/rpcs3/Emu/RSX/Overlays/overlay_message_dialog.cpp`,
`refs/rpcs3/rpcs3/Emu/RSX/Overlays/overlays.cpp`.

Aucun build. Tout ce qui suit est une lecture croisée du code et des références.

---

## 1. Les valeurs de bouton et ce que chaque type peut rendre

**Les codes sont justes.** `cellMsgDialog.h:56-64` : `NONE=-1`, `INVALID=0`,
`OK=1`, `YES=1`, `NO=2`, `ESCAPE=3`. `msgdialog.cpp:27-30` les reprend
exactement, et les masques de type (`1<<0`, `1<<2`, `0<<4/1<<4/2<<4`, `1<<7`)
sont ceux de `cellMsgDialog.h:26-44`. Rien n'est transcrit de mémoire, et
`cellSysutil.cpp:652-653` redéfinit `BUTTON_OK = 2u<<4` sans se contredire.

**Ce que chaque type peut réellement rendre** (`overlay_message_dialog.cpp:139-196`,
`show()` :326-345, plus le chemin de fermeture) :

| type | Croix | Cercle | `Close()` sans pression |
| --- | --- | --- | --- |
| `BUTTON_TYPE_OK` (`0x20`) | `OK = 1` | ignoré (`:158-162`) | `NONE = -1` |
| `BUTTON_TYPE_YESNO` (`0x10`) | `YES = 1` | `NO = 2` | `NONE = -1` |
| `BUTTON_TYPE_NONE` + cancel actif | ignoré (`:163-167`) | `ESCAPE = 3` | `NONE = -1` |
| `BUTTON_TYPE_NONE` + `DISABLE_CANCEL_ON` | ignoré | ignoré (`:329`, `interactive = !type.disable_cancel`) | `NONE = -1` |

`button_for()` (`msgdialog.cpp:72-91`) reproduit cette table **ligne pour ligne**,
y compris le cercle avalé par un dialogue OK et la croix avalée par un
dialogue à annulation seule. C'est la partie solide du commit.

**`policy_button()` (`msgdialog.cpp:128-135`) ne reproduit pas cette table.**
Trois écarts, dont deux de la même famille que le défaut que le commit
prétend corriger (le `pxp` : « un dialogue OK recevait ESCAPE » ; ici c'est
« un dialogue à annulation seule reçoit OK ») :

### F1 — `AutoConfirm` rend `OK = 1` sur un dialogue à annulation seule

`msgdialog.cpp:130` : `if (p == UiPolicy::AutoConfirm) return BUTTON_OK;` — sans
regarder le type. Or `overlay_message_dialog.cpp:158-166` avale la croix quand
`cancel_only` : la console **ne peut pas** produire 1 sur un `BUTTON_TYPE_NONE`.
Un titre qui ouvre « Appuyez sur O pour continuer » et branche sur le bouton
reçoit 1 au lieu de 3, c'est-à-dire un bouton qui n'existe pas sur son écran.
Valeur honnête pour ce type : `ESCAPE = 3` (la seule sortie interactive), et
`BUTTON_NONE = -1` quand `DISABLE_CANCEL_ON` est posé (aucune sortie
interactive — voir F3).

### F2 — `policy_button()` ignore `DISABLE_CANCEL_ON`, `button_for()` le respecte

`msgdialog.cpp:87` teste `DISABLE_CANCEL_ON` ; `msgdialog.cpp:132-134` ne le
teste pas. Un dialogue `BUTTON_TYPE_NONE | DISABLE_CANCEL_ON` est
**non interactif** dans la référence (`overlay_message_dialog.cpp:329`) : aucune
pression ne le ferme, seul `cellMsgDialogClose` le fait, et il rend alors `-1`.
Sous `PS3BASE_UI=cancel`, notre code lui rend `ESCAPE = 3`, valeur que ce
dialogue ne peut pas produire. La politique et le chemin pad se contredisent
sur le même type — c'est le signe que `policy_button` a été écrit à côté de
`button_for` au lieu d'être exprimé avec lui.

### F3 — la politique ferme les dialogues de progression

`cellMsgDialogProgressBar{Inc,SetMsg,Reset}` exigent un dialogue ouvert
(`sysutil_hle.h:846-849` : `if (!open) return MSG_ERR_DIALOG_NOT_OPENED`).
Une barre de progression s'ouvre typiquement en
`BUTTON_TYPE_NONE | PROGRESSBAR_SINGLE | DISABLE_CANCEL_ON`, avec `callback = 0`,
et se ferme par `cellMsgDialogClose` à la fin du travail. Sous la politique
par défaut, elle est répondue au bout de 33 ms et **chaque** mise à jour de barre
retourne ensuite `0x8002b302` là où RPCS3 retourne `CELL_OK` : le titre voit ses
appels échouer sur un dialogue qui, avant ce commit, restait ouvert et
fonctionnait. C'est le seul endroit où la politique introduit une régression et
non un déblocage.

**Correction minimale (3 lignes), à faire dans `policy_button` :**

```
1. progress_bar_count != 0        -> ne jamais répondre (affichage d'état)
2. BUTTON_TYPE_NONE + disable     -> BUTTON_NONE (-1)   [ou ne pas répondre]
3. BUTTON_TYPE_NONE               -> ESCAPE (3)
4. BUTTON_TYPE_OK / YESNO         -> 1 / (1 ou 2)
```

---

## 2. Le délai de 33 ms et le double callback

**Pas de double callback. Le chemin est propre.**

Trace de « j'ouvre puis j'appelle `Close()` tout de suite » :

1. `open()` (`msgdialog.cpp:190-193`) passe l'état à `Closing`,
   `pending_button = 1`, `close_at = now + 33 ms`, et **ne délivre rien**.
2. `close_dialog(0)` (`:210-215`) : `state != Closed`, `delay == 0` →
   `button = pending_button` (1) → `resolve_locked(1)` → `g_dlg = Dialog{}`
   (**Closed**) → `deliver()` → un seul `sysutil_post`.
3. Le tick suivant, `on_pad` (`:293-297`) : `state == Closed` → retour immédiat,
   et il ne fait que rafraîchir `g_prev_buttons`. Aucun second `deliver`.

`resolve_locked` remet l'état à zéro **avant** `deliver` et hors du chemin de
`on_pad` la livraison se fait hors du verrou (`:331-332`), donc pas de
re-entrance possible. `abort()` (`:224-241`) vide l'état sans callback, comme
`cellMsgDialogAbort` (`cellMsgDialog.cpp:548-585`, « this shouldn't call
on_close »), et un tick ultérieur ne peut plus rien délivrer. Le délai lui-même
est exact : `kAutoAnswerMs * 80000` (`:193`) avec un timebase de
80 000 000 Hz (`ppu_ops.cpp:33-37`) — 2 640 000 ticks = 33,0 ms pile.

Trois défauts restent sur ce chemin, aucun n'étant un double callback :

### F4 — `close_dialog()` sur un dialogue ouvert rend 1, la référence rend -1

`msgdialog.cpp:211` : `BUTTON_OK` quand l'état était `Open`. Or dans la
référence, un `Close()` sans pression délivre `return_code`, qui vaut
`CELL_MSGDIALOG_BUTTON_NONE` depuis le constructeur
(`overlay_message_dialog.cpp:63`), est passé tel quel à `on_close`
(`overlays.cpp:515-517`), et le chemin sans overlay l'écrit explicitement
(`cellMsgDialog.cpp:143`). Le commentaire `msgdialog.cpp:207-209` (« firmware's
close is *as if the confirm button was pressed* ») n'est adossé à aucune ligne
de la référence : c'est exactement le genre d'affirmation non sourcée que
`AGENTS.md` interdit. Conséquence observable : un titre qui affiche son propre
travail puis fait `Close(0)` reçoit « le joueur a validé » là où la console dit
« rien n'a été pressé » — un titre qui journalise ou branche sur le bouton prend
la mauvaise branche, silencieusement. Le correctif est d'une ligne
(`BUTTON_OK` → `BUTTON_NONE`) et passe sans dommage par `deliver()`, qui
signe-étend déjà (`:143`).

### F5 — un `Close(delay > 0)` pendant `Closing` est exécuté immédiatement

`msgdialog.cpp:210` : `if (delay_ms == 0 || g_dlg.state == State::Closing)`.
Avec la politique active, l'état est **toujours** `Closing` après `open()`, donc
`cellMsgDialogClose(1000.0f)` ferme tout de suite. RPCS3 enregistre
`wait_until` et le fil `msg_dlg_thread` attend l'échéance
(`cellMsgDialog.cpp:515-547`, `:109-155`) ; un second `Close(d)` réarme même
l'attente. Ici le délai demandé disparaît, et la ligne de journal affiche
« close(1000 ms) -> closed » sans que rien n'ait attendu. `has_pending_button`
(`msgdialog.cpp:56`) est écrit et **jamais lu** : c'est l'empreinte de la
distinction manquante — `Closing` mélange « fermeture programmée par `Close` »
et « réponse programmée par la politique ».

### F6 — 33 ms n'a aucune marge, et la marge n'est pas le bon paramètre

Le commentaire `:35-37` dit « deux images à 60 Hz ». Deux images font 33,33 ms :
la marge est **négative** de 0,33 ms. Un titre à 30 Hz qui ferme à l'image
suivante perd la course et reçoit ensuite `0x8002b302` de son `Close()`. Comme
le seul coût d'un délai plus long est 100 ms d'attente pour un titre bloqué sur
le callback — et qu'aucun titre n'est débloqué par ce délai s'il ne sonde pas le
pad (section 3) — la valeur sûre est de l'ordre de 100-250 ms, réglable
(`PS3BASE_UI_DELAY_MS`). Noter que le test actuel **fige** le délai sous 40 ms
(`drain()` avance de 40 ms) : allonger le délai demande de changer le test.

---

## 3. Un titre qui n'appelle jamais `cellPadGetData`

**Le blocage silencieux subsiste, et il est maintenant pire qu'avant.**

`msgdialog::on_pad` n'a **qu'un seul appelant** : `cellPad.cpp:392`, dans
`fill()`, c'est-à-dire dans `cellPadGetData` / `cellPadGetDataExtra`
(`cellPad.cpp:719`, `:617`). Le délai de 33 ms est donc évalué **uniquement**
quand le titre sonde le pad. Un titre qui ouvre un dialogue puis attend son
callback sans sonder le pad (menu, écran de fin, boucle `cellSysutilCheckCallback`)
laisse le dialogue en `Closing` pour toute la session : le callback n'arrive
jamais, exactement le défaut que le commit devait supprimer. La différence est
que le journal affirme désormais « answering button 1 in 33 ms », ce qui envoie
la lecture vers une cause inexistante. Le commentaire de
`runtime/include/runtime/msgdialog.h` (« on_pad … already runs once per guest
frame ») est une hypothèse, pas une garantie : `on_pad` tourne une fois par
*appel à `cellPadGetData`*.

**Correction minimale, sans nouveau fil, sans build :**

```cpp
/* msgdialog.cpp — la même transition, appelable hors du pad */
bool tick() {
    int32_t fire = BUTTON_NONE; uint32_t cb = 0, ud = 0;
    {
        std::lock_guard lk(g_lock);
        if (g_dlg.state != State::Closing) return false;
        if (ppu::timebase() < g_dlg.close_at) return false;
        fire = g_dlg.pending_button; cb = g_dlg.callback; ud = g_dlg.userdata;
        g_dlg = Dialog{};
    }
    deliver(cb, ud, fire);       /* hors du verrou : deliver prend le verrou sysutil */
    return true;
}
```

et l'appeler depuis **`cellSysutilCheckCallback`** (`cellSysutil.cpp:106`), juste
avant la boucle de vidage : tout titre qui attend un callback appelle cette
fonction (c'est la seule façon de recevoir celui qu'on vient de poster), donc la
livraison est garantie et l'ordre « tick puis vidage » est correct. Appeler
aussi `tick()` en tête de `is_open()` couvre le titre qui sonde l'état sans
jamais vider la file ; `on_pad` remplace alors sa branche `Closing` (`:305-312`)
par `tick()`. Un titre qui ne sonde ni le pad, ni les callbacks, ni `is_open()`
n'attend rien : il n'y a rien à débloquer. Coût : une fonction, deux appels,
aucun agrégat nouveau. Le verrou reste pris dans le même ordre
(msgdialog → sysutil) que `resolve_locked` aujourd'hui ; ne pas appeler `tick()`
en tenant `g_lock`.

---

## 4. Le test : peut-il passer sur une faute ?

**Non pour les trois politiques, oui pour à peu près tout le reste — et il
verrouille deux des défauts ci-dessus.**

### F7 — le cas « OK » n'est pas un dialogue OK

`tests/msgdialog_policy.cpp:93` : `open(0x00000002u /* OK */, …)`. `0x2` vaut
`SE_MUTE_ON`, **pas** `BUTTON_TYPE_OK` (qui est `0x20`) : `0x2 & 0x70 == 0`, donc
c'est un dialogue **à annulation seule**. Le commentaire ment sur le type, et
la vérification `:100` (« the default answer is button 1 (OK/YES) ») passe
précisément parce que F1 existe. `0x2` est aussi utilisé à `:116` (là
correctement étiqueté `NONE`), `:125`, `:138`, `:139`. **Aucun test n'ouvre un
dialogue `0x20`.** Le test ne distingue donc pas « un dialogue OK rend 1 » de
« un dialogue à annulation seule rend 1 » : il ne peut pas voir F1, il le
consacre. Toute correction de F1 rend le test rouge (`:100` et `:132`), ce qui
est la définition d'un test écrit depuis l'implémentation et non depuis la
référence.

### Ce qui est bien couvert

- Les **trois politiques sont distinguées** : `1` (défaut), `2` (annuler sur
  oui/non), `3` (annuler sur annulation seule), et `wait` laisse ouvert puis
  `Close()` délivre. Substituer une politique constante à `ui_policy()` fait
  échouer une section : la couverture du choix est réelle.
- Le **timebase factice est avancé** : `g_ticks += 40 * 80000` (`:76`) puis
  `on_pad`. L'unité correspond au runtime (`ppu_ops.cpp:35`, 80 MHz exact), donc
  aucune dérive d'unité ne peut être masquée par le test.
- La délivrance est **synchrone** dans le faux `sysutil_post` (`:43-46`), donc
  un double callback serait vu (`size() == 1`), pas seulement un callback tardif.
- L'ordre n'est pas fragile *aujourd'hui* : toutes les pressions sont nulles
  (`buttons[8] = {0}`), donc `pressed = now & ~prev = 0` quel que soit
  `g_prev_buttons` hérité d'une section précédente. **Mais** `g_prev_buttons`
  et `g_prev_valid` sont des statiques du `.cpp` inclus, jamais réinitialisés :
  le premier test qui simulera une pression héritera de l'état de la section
  d'avant. À noter avant d'ajouter des cas.
- Le `unsetenv` de `:136` suivi de `setenv("wait")` à `:137` est mort.

### Ce qui manque (une implémentation fautive passerait)

- **Aucun contrôle « toujours ouvert avant l'échéance »** : `drain()` saute
  directement à +40 ms. Un délai de 0, un `close_at` dans le passé, ou une
  résolution immédiate à l'`open()` passent tous les 17 checks. Le test prouve
  « ça finit par répondre », pas « ça répond après le délai ».
- **`button_for()` n'est jamais exercé** : toutes les pressions sont nulles. Une
  croix et un cercle inversés sur un oui/non — la table que le commit recopie
  de l'overlay — passeraient.
- Valeur littérale `PS3BASE_UI="default"` jamais posée (seul `unsetenv`), et
  repli sur valeur inconnue jamais testé.
- `progress_bar_inc` sur un dialogue fermé (F3) non couvert, alors que c'est la
  régression concrète.
- Le nombre annoncé (« 17 checks ») est exact ; je les ai comptés.

---

## 5. Les autres dialogues

- **`cellOskDialog`** : la politique ne s'y transpose **pas** telle quelle — un
  champ de texte n'a pas de bouton affirmatif, et répondre automatiquement
  reviendrait à fabriquer une saisie ; l'analogue honnête est le résultat
  *abort* (`2`, déjà écrit par `cellOskDialog.cpp:180`) après le même délai, et
  aujourd'hui `cellOskDialog.cpp:152-163` laisse le dialogue ouvert sans
  `PS3BASE_OSK_TEXT`, c'est-à-dire dans le même blocage silencieux que le
  msgdialog avant ce commit.
- **`cellGameContentErrorDialog`** : il passe déjà par `msgdialog::open` avec
  `callback = 0` (`cellGame.cpp:578`), donc la politique s'y applique
  mécaniquement et **sans effet** (personne ne lit de bouton) ; la vraie
  divergence reste que les types `_EXIT` doivent terminer le titre dans
  `open_exit_dialog` (`cellMsgDialog.cpp:344-370`), ce que `cellGame.cpp:573`
  journalise déjà. Idem `cellSaveData.cpp:638`.

---

## 6. Conclusion

### À corriger maintenant

1. **F1 + F2 + F3 — `policy_button` ne doit rendre que des valeurs que le type
   peut rendre.** Annulation seule : `ESCAPE` si interactif, `NONE (-1)` si
   `DISABLE_CANCEL_ON` ; dialogue à barre de progression : ne jamais répondre ;
   OK/YESNO : 1 / (1 ou 2). C'est le défaut central du commit — le même que
   celui qu'il corrige, dans l'autre sens.
2. **F7 — `tests/msgdialog_policy.cpp:93` doit ouvrir `0x20`**, et un cas
   « annulation seule sous `default` » doit attendre 3 (ou -1). Tel quel, le test
   est le garde-fou de la faute.
3. **F4 — `close_dialog` sur un dialogue ouvert doit rendre `BUTTON_NONE (-1)`**,
   comme `overlays.cpp:515-517` et `cellMsgDialog.cpp:143` ; le commentaire
   `:207-209` doit citer ces lignes ou disparaître. Le check du test `:131-133`
   change avec.
4. **Section 3 — sortir l'échéance de `on_pad`** (`tick()` appelé depuis
   `cellSysutilCheckCallback` et `is_open()`), sinon le blocage silencieux que
   le commit prétend supprimer survit à tout titre qui ne sonde pas le pad.
5. **F5 — `close_dialog(delay > 0)` ne doit pas être avalé** quand l'état est
   déjà `Closing` : soit garder le délai, soit distinguer les deux `Closing`
   (`has_pending_button` est là pour ça et n'est jamais lu).
6. **F6 + journal — délai à 100-250 ms** (marge réelle, réglable) et **journaliser
   la valeur brute de `PS3BASE_UI`** : aujourd'hui une faute de frappe
   (`PS3BASE_UI=canel`) est traitée comme `default` et le journal affiche
   « PS3BASE_UI=default », ce qui envoie le diagnostic sur la mauvaise piste.
   Au passage : `PS3BASE_UI_LOG` est documenté (`ui-systeme.md:61`) et
   implémenté nulle part, et `wait` est absent du tableau des valeurs (`:57`).

### Acceptable tel quel

- Les codes `OK/YES = 1`, `NO = 2`, `ESCAPE = 3`, `NONE = -1` : conformes à
  `cellMsgDialog.h:56-64`.
- `button_for()` : copie fidèle de `overlay_message_dialog.cpp:139-196`, y
  compris les pressions avalées.
- Le **chemin `Closing`** : pas de double callback, `Close()` gagne la course,
  « ouvert » et « répondu » restent deux événements observables, la livraison
  passe par la file `sysutil` sur le thread invité.
- Les codes de retour `BUSY (0x8002b105)`, `NOT_OPENED (0x8002b302)`,
  `PARAM (0x8002b301)` et l'`Abort` sans callback : conformes à
  `cellMsgDialog.cpp:376-416`, `:515-585`.
- L'arithmétique du timebase (80 MHz exact, pas de dérive d'unité).
- Le test, pour ce qu'il couvre : déterministe, timebase factice, trois
  politiques réellement distinguées, double callback détectable.
- La divergence assumée avec RPCS3 sans interface (`BUSY` à l'ouverture) :
  documentée et arbitrée dans `ui-systeme.md:78-85`, ce n'est pas un défaut de
  ce commit.
- Défaut adjacent, hors périmètre mais à noter : `open()` valide moins que
  `cellMsgDialogOpen2` (`cellMsgDialog.cpp:380-416` — pas de test
  `type & -0x33f8`, pas de croisement `default_cursor`/`progress_bar_count`) ;
  un oui/non avec bits de barre de progression est accepté ici et refusé par la
  référence. À traiter dans un commit de conformité des paramètres.
