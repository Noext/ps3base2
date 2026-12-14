# RUNBOOK — matin du 14/12

**But.** Exécuter, dans l'ordre, les seules mesures qui peuvent encore changer
une décision. Tout est en commandes réelles ; chaque commande dit ce qu'elle
répond, ce qu'on attend, et **ce que chaque issue possible décide**.

**Où.** Toutes les commandes partent de la racine du dépôt :

```sh
cd /root/Dev/ps3/moteur/ps3base2
export FORGE_URL=http://192.168.100.184:8000
```

`FORGE_URL` est une variable de **la machine hôte** (le script qui poste). Elle
n'atteint **jamais** la console : rien de ce qui est exporté ici ne change le
run. Tout ce qui doit changer le comportement du jeu est **cuit dans la DLL**
(voir règle 7).

Durée : ~1 h tant que la console est occupée (blocs 0, A1, B1, préparation),
puis ~1 h par run (480 s de run + collecte). Compter 6 runs pour le bloc B.

## Règles de lecture — à ne pas contourner

1. **Un run seul ne prouve rien.** Même build, p50 de 39,0 à 46,2 ms et
   `≥50/min` de 34 à 226 selon le run. `stackop` mesuré deux fois : 38,3 puis
   43,4. Un écart < 3 ms sur un couple de runs est du bruit.
2. **Contenu apparié.** `gta_walk` ne rejoue pas la même scène : `draws/image`
   va de 848 à 1 471 à DLL identique. Le p50 brut compare des décors. Seule la
   bande **par image** `950-1150` (rétention **≥ 20 %**) et le **coût par draw**
   survivent.
3. **`≥60/min` dans la bande est inexploitable** : 1 à 10 événements par run.
   Ce critère se lit sur le **run complet**, jamais dans la bande, et il ne
   départage pas deux bras.
4. **Même créneau.** Jamais de comparaison de niveaux entre créneaux. Base et
   variante s'entrelacent : A1 B1 B2 A2 A3 B3.
5. **Un build-id = un run**, définitivement. Une resoumission rend `409`
   (code 7 chez `forge-client.py`) : on ne réessaie pas, on prend une réplique
   (commit vide, `.text` identique).
6. **Seuls les leviers bilatéraux raccourcissent la trame.** Toute ms libérée
   d'un seul étage revient en famine (`FIFO 84,1 → 77,7 %`, famine
   `6,1 → 8,6 ms`, trame `38,1 → 38,7`). Un levier monolatéral ne se mesure
   que pour être **écarté**, pas pour être cru.
7. **Rien ne se pose à l'exécution, tout est cuit.** Une variable
   d'environnement **ne peut pas** être transmise à un run Xbox : `uwp_entry`
   pose l'environnement après le chargement de la DLL (aucun héritage), aucun
   `env.txt` n'est lu, `settings.ini` ne transporte que les options déclarées,
   le POST Forge n'a pas de champ `env`. Donc **chaque DLL agit avec ses
   défauts cuits** et un log est illisible sans la ligne `features:` en tête
   (`FEATURES-LINE.md`) : sans elle, le levier est *indéterminé*. Corollaire
   déjà vérifié : `gta-86e8c6e38838` (« cull 25 % ») avait `fraction=0` cuit →
   run **identique à la base** ; le build figé est `gta-2118a1502fdd`.

Modèle de référence (`MODELE-TRAME`) :
`frame = 5,4 + 0,0199·draws + 0,70·µs_draw + famine` ;
**−25 % de draws ≈ −5,7 ms**, **−28 % nécessaire pour 33,4 ms**.

## État à 00 h 40 (à re-vérifier, il bouge)

| | |
|---|---|
| console | `busy`, run `lego` `run-1797205680062471645-389652` en collecte (t=1500 s) |
| file | 2 `lego` queued, **2 `gta` déjà queued** : `census` et `SSBO` (voir bloc C) |
| build-ids consommés | `d2bac1f32b5f`, `f882bc03603b` (bases), `40f2084188d6` (stackop repl1), `76c510789414`, `b7f244d62dc2`, `a45f11f7b7fb`, `2dc2ca3fef68` |
| build-ids libres | `7a8206902f6f`, `24e55e60f3a0` (stackop) · `45a878b1ab9b`, `3effa21d71a8` (base, `.text` `90ae4461…` = celui de `d2bac1f`) · `86e8c6e38838` (**cull inerte : `fraction=0` cuit, ne pas soumettre** ; le cull figé est `gta-2118a1502fdd`) |

Conséquence immédiate : **le bloc B ne peut pas faire 3 + 3 avec les ids
existants** (2 stackop, 2 base libres). Voir B2.

---

# Bloc 0 — préflight (lecture seule, 2 min)

### 0.1 La file et la console

```sh
python3 scripts/forge-client.py runs --limit 0
curl -s "$FORGE_URL/api/console"
```

**Répond** : une ligne par run (`id  status  game  build_id  submitted_by
created_at`) et l'état de la console (`status`, `current_run`).

**Attendu** : `status: "busy"` avec un run `lego`, et des `queued` par jeu.

| issue | décision |
|---|---|
| console `free/idle/ready`, aucun `lego` actif ni abandonné < 90 s | la fenêtre est propre : enchaîner |
| console `busy` sur `lego` | **ne rien soumettre.** Faire 0.3, A1, B1, et préparer les builds. `xbox-submit-clean.py` sait attendre ; les soumissions `boot_menu` (C3) non — les garder pour la fin |
| un `gta` déjà `queued`/`running` | le laisser finir : c'est probablement C1/C2 (00 h 10). Ne pas doubler |

### 0.2 Les build-ids encore libres

```sh
for b in gta-7a8206902f6f-e3b0c4 gta-24e55e60f3a0-e3b0c4 \
         gta-45a878b1ab9b-e3b0c4 gta-3effa21d71a8-e3b0c4 \
         gta-2118a1502fdd-e3b0c4; do   # cull figé ; PAS gta-86e8c6e38838 (inerte, fraction=0)
  echo "$b : $(python3 scripts/forge-client.py runs --build-id "$b" 2>/dev/null | grep -c '^run-') run(s)"
done
```

**Répond** : combien de runs chaque id a déjà consommés. **Attendu** : `0` pour
les cinq. Toute ligne à `1` ou plus = id mort, il faut une réplique (B2).

### 0.3 Le candidat est-il vraiment sur le NAS

```sh
python3 scripts/xbox-nas-verify.py gta-7a8206902f6f-e3b0c4
```

**Répond** : présence, taille, md5 lus en flux (aucune copie locale) et
sentinelles de sonde. **Attendu** : `ARMABLE`, md5 `fd9816df…`.

| issue | décision |
|---|---|
| `ARMABLE` | soumettre |
| `NON-ARMABLE` (md5/taille) | **ne pas soumettre** : la DLL du bac n'est pas celle décrite ; re-déposer depuis l'atelier |
| `OBJET TROP PETIT` | c'est le JSON qui a été pris pour la DLL : corriger le dépôt |

---

# Bloc A — trancher la question posée à Maxime (culling)

**La question** (`DECISION.md`) : accepte-t-on de retirer ~20–25 % des draws les
plus petits — popping sur débris, petits props, particules, géométrie fine
lointaine — pour atteindre 30 fps verrouillés, ou garde-t-on l'image intacte et
révise-t-on la cible ?

Le culling est **hors fidélité par construction** : aucun run de ce build ne
valide l'objectif (33,4 ms). Il ne valide **que le modèle de trame**. Si le
modèle est faux, tout le reste du plan tombe : c'est pour ça que ce bloc passe
avant les autres.

### A1 — Le levier est-il armable ? (sans run, 1 min)

`gta-86e8c6e38838` est étiqueté `cullfrac-25`, mais son JSON compagnon est
explicite : *« PS3BASE_CULL_FRACTION absent/=0 : aucun saut »*, `aucun_run:
true`, et le commit ne touche **que** `wgpu_backend.cpp`.

```sh
git -C /root/Dev/ps3/moteur/cull-exp-wt show --stat 86e8c6e38838
git -C /root/Dev/ps3/moteur/cull-exp-wt show 86e8c6e38838 -- runtime/src/platform/uwp_entry.cpp
grep -n "CULL_FRACTION" /root/Dev/ps3/moteur/cull-exp-wt/runtime/src/settings.cpp
grep -rn "env.txt" /root/Dev/ps3/moteur/cull-exp-wt/runtime/src/platform/uwp_entry.cpp
```

**Répond** : d'où la valeur peut venir. **Attendu** : `--stat` ne montre que
`runtime/src/gpu/wgpu_backend.cpp` ; `git show` sur `uwp_entry.cpp` est **vide** ;
`grep` sur `settings.cpp` ne rend **rien** ; `env.txt` n'apparaît que dans un
commentaire.

**Ce que ça veut dire — les quatre canaux sont fermés :**

| canal | verdict | preuve |
|---|---|---|
| variable d'environnement du processus | **impossible** | l'app UWP est lancée par le portail ; `ps3base_uwp_main` **pose** l'environnement (`SetEnvironmentVariableW` + `_putenv_s`) après le chargement de la DLL. Aucun héritage du lanceur. Le commentaire du code le dit : *« uwp_entry pose l'environnement APRES le chargement de la DLL »* |
| `LocalState\env.txt` | **impossible dans cet arbre** | aucun lecteur : `grep env.txt runtime/` ne rend qu'un commentaire. Les builds qui le lisent sont les branches LEGO ; `xbox-nas-verify.py` le rappelle : *« les builds livrés ne lisent jamais env.txt »* |
| `settings.ini` | **impossible** | `settings::apply_env()` ne pose que les options **déclarées** dans la table `settings::options()` ; `PS3BASE_CULL_FRACTION` n'y est pas. Et le fichier est `<exe_dir>/user/settings.ini`, côté installation en lecture seule sur Xbox |
| charge utile du run (API Forge) | **impossible** | le POST ne transporte pas d'environnement (`forge-client.py` n'a pas d'option `--env` ; `xbox-submit-clean.py` poste `probes.watchdog_identical=0` et rien d'autre) |

Les sentinelles existent bien dans ce build (`LocalState\sessionframes` arme la
sonde hist), mais **aucune** n'arme la fraction de culling.

**Décision** : lancer `gta-86e8c6e38838` tel quel mesure un run **identique à la
base** (`fraction=0`, aucun draw sauté). **Ne pas dépenser 3 runs là-dedans**,
et **ne pas chercher à poser l'option** : les quatre canaux sont fermés, les
kill-switch ne valent qu'hors console. Le build figé existe déjà → **A2**. La
recette de ce build est conservée en A3 (archive, rien à rebâtir).

### A2 — Le build **figé à 25 %** existe : `gta-2118a1502fdd` (aucun run à dépenser)

Puisqu'aucun réglage ne peut être posé, la seule voie est un binaire dont le
défaut **est** 25 %. Il a été bâti (`_build-cull25`, défaut `kCullFractionDefault=25.0`,
`fraction` lue à l'exécution n'étant plus qu'une surcharge hors console) et son
run a déjà rendu la preuve d'armement : `skipped=275 of 1100 (25,0%)`.

```sh
python3 scripts/xbox-verdict.py <run_gta-2118a1502fdd> --window 180 --content-band 712-862
grep -m4 -E 'features:|cull: (EXPERIENCE|plan|skipped)' /tmp/opencode/logs/<run_id>.log
```

**Répond** : la ligne `features:` (levier effectif + `features_hash`), puis
l'armement et le compte réellement sauté.
**Attendu** : `features: build=gta-2118a1502fdd … cull_fraction=25 …`, puis
`cull: EXPERIENCE HORS FIDELITE active … fraction=25.00%`,
`cull: plan n=1100 k=275 sort_us=18.2`, `cull: skipped=275 of 1100 (25.0%)`.

| issue | décision |
|---|---|
| `features:` absente du journal | run **indéterminé** : le jeter (ou relancer sur un build qui porte la ligne) |
| `fraction=0.00%` dans `features:` | mauvais binaire : le patch de A3 n'est pas dedans, ne pas mesurer |
| `fraction=25.00` + `skipped≈k` | le levier existe : **A4** |
| le journal du run est introuvable | une réplique est nécessaire : commit vide, `.text` identique, build-id neuf |

### A3 — Recette du build figé (⚠ FAIT — à refaire seulement si perdu)

Une seule ligne, dans l'arbre `cull-exp-wt`, puis un build neuf (l'atelier
`ps3-build-gta`, ~66 s) et un build-id neuf :

```sh
# worktree neuf : ne pas deplacer cull-exp-wt sous les pieds d'un autre agent
git -C /root/Dev/ps3/moteur/cull-exp-wt worktree add /root/Dev/ps3/moteur/_build-cull25 -d 86e8c6e3
cd /root/Dev/ps3/moteur/_build-cull25
grep -n "return 0.0;" runtime/src/gpu/wgpu_backend.cpp   # cull_exp_env_fraction
# remplacer le retour par defaut de cull_exp_env_fraction par 25.0
#   if (!e || !*e) return 0.0;  ->  if (!e || !*e) return 25.0;
sed -i 's/if (!e || !\*e) return 0\.0;/if (!e || !*e) return 25.0;/' runtime/src/gpu/wgpu_backend.cpp
git diff --stat          # attendu : 1 fichier, 1 ligne
git commit -am "cull-frac: defaut 25 % cuit dans le binaire (hors fidelite)"
git commit --allow-empty -m "replica cullfrac-25"
git bundle create - HEAD ^7ebe89e9 | curl -T - '<inbox>/cullfrac25.bundle'
# atelier : /w/build-variant.sh <sha> --label cullfrac25
```

Ensuite dépôt NAS + contrôle :

```sh
python3 scripts/xbox-nas-verify.py gta-2118a1502fdd-e3b0c4
```

**Répond** : un binaire où la fraction vaut 25 **sans** aucune variable.
**Attendu** : `ARMABLE`, et `features: … cull_fraction=25` au démarrage — la
surcharge par `env` n'existe qu'à l'atelier et ne prouve rien en console.

| issue | décision |
|---|---|
| build vert, `cull_fraction=25` dans `features:` | le levier existe : A4 |
| `cull_fraction=0` malgré le patch | le patch n'est pas dans le binaire (mauvais `sha` au bundle) : recommencer, ne pas mesurer |
| l'atelier est indisponible | **la question se tranche sans mesure** : le modèle dit `−25 % ≈ −5,7 ms`, `−28 %` pour 33,4. Maxime décide sur ce chiffre, ou on attend le build |

### A4 — Mesurer ce que 25 % de draws retirent à la trame

**Piège de bande, à lire avant de lancer.** Ces 75 % de draws déplacent la
distribution : si le journal compte les draws **soumis**, le bras cull vit vers
`0,75 × 950`–`0,75 × 1150` = **712–862**, et garder `950-1150` ne retiendrait
que les scènes les plus lourdes — biais dans le mauvais sens. Le run
s'auto-vérifie : lire `draws/img med` du bras cull et le comparer au bras
stackop.

Ordre (un bras cull contre **stackop du même créneau**, jamais contre la base) :

```sh
# si le run cull de gta-2118a1502fdd existe déjà (A2), ne PAS resoumettre (409) :
python3 scripts/xbox-submit-clean.py gta-7a8206902f6f-e3b0c4   # stackop du même créneau
python3 scripts/xbox-verdict.py <run_cull>   --window 180 --content-band 712-862
python3 scripts/xbox-verdict.py <run_stackop> --window 180 --content-band 950-1150
```

Vérifier d'abord `features: … cull_fraction=25` dans le log : sans cette ligne,
le bras cull est *indéterminé* et le couple ne vaut rien.

**Attendu** : cull `draws/img med ≈ 0,75 ×` stackop, `µs/draw` comparable
(18,8–20), `p50` en bande **≈ 5,7 ms plus bas** que stackop (36,6 → ≈31).

| issue | décision |
|---|---|
| draws bien −25 % (`plan k≈0,25·N`, `skipped≈k`, `draws/img` à 0,75×) **et** p50 en bande −5 à −6 ms | **modèle confirmé.** Le prix est visuel, pas temporel : c'est la décision de Maxime, à documenter avec le coût visuel (C3) |
| draws bien −25 % **et** p50 en bande à ±1 ms | **le modèle est faux.** `b = 19,9 µs/draw` tombe sur le seul levier qui ne déplace pas l'équilibre FIFO/PPU. **Arrêter la campagne et revoir `MODELE-TRAME` avant toute autre conclusion** |
| `draws/img med` reste ≈ celui de stackop | la courbe compte les draws **sautés** : garder la bande `950-1150` et relire ; ne pas conclure d'un `% gardé` effondré |
| p50 baisse mais `≥60/min` du run complet monte | le gain est réel mais ne sert pas le critère : les pics sont la cible, pas la médiane |
| `skipped` ≠ `k` ou `plan` absente | **l'outil est cassé, pas le modèle** : rien à conclure, corriger le plan (ex aequo au seuil) |

---

# Bloc B — valider le meilleur fidèle (`stackop` 36,6 ms, 2 runs, non prouvé)

### B1 — Inventaire (déjà fait en 0.2)

`stackop` libres : `7a8206902f6f`, `24e55e60f3a0`. Base libre : `45a878b1ab9b`,
`3effa21d71a8` (`.text` `90ae4461…`, identique à `d2bac1f`/`f882bc`, donc
**valables en `gta_walk`** bien que bâtis pour `boot_menu`).

### B2 — Les répliques manquantes (⚠ BÂTIR) ou le repli n = 2

3 runs/bras exigent 6 ids : il en manque **1 stackop et 1 base**. Deux commits
vides suffisent (même arbre, `.text` md5 identique à vérifier) :

```sh
cd /root/Dev/ps3/moteur/cull-exp-wt        # depot commun aux worktrees

# replique stackop : arbre de la tete stackop (6320e132)
git worktree add /root/Dev/ps3/moteur/_repl-stackop4 -d 6320e132
git -C /root/Dev/ps3/moteur/_repl-stackop4 commit --allow-empty -m "replica stackop 4"
git -C /root/Dev/ps3/moteur/_repl-stackop4 bundle create - HEAD ^6320e132 \
  | curl -T - '<inbox>/stackop4.bundle'

# replique base : arbre vanilla 76ae9448 (arbre a7b3d113)
git worktree add /root/Dev/ps3/moteur/_repl-base3 -d 76ae9448
git -C /root/Dev/ps3/moteur/_repl-base3 commit --allow-empty -m "replica base 3"
git -C /root/Dev/ps3/moteur/_repl-base3 bundle create - HEAD ^76ae9448 \
  | curl -T - '<inbox>/base3.bundle'

# atelier, pour chacun :  /w/build-variant.sh <sha> --label repl-b3
```

Puis dépôt NAS, `python3 scripts/xbox-nas-verify.py <id>` et contrôle du `.text` :
`objcopy --dump-section .text=/dev/stdout <dll> | md5sum` doit rendre
`45f1004158477ceca9b77cc2382123e3` (stackop) ou
`90ae4461f8838ccd05839817f5b4b3d0` (base).

**Repli sans atelier** : 2 + 2 (`45a878`, `3effa2` contre `7a82`, `24e5`).
`xbox-abab.py` rendra alors `indetermine — il manque X runs par bras` : c'est un
**signe**, pas une preuve, et cela **consomme les deux ids `boot_menu`** (C3
devient impossible). Choisir en connaissance de cause : **B d'abord**.

### B3 — Les six soumissions, dans cet ordre

Une à la fois ; `xbox-submit-clean.py` attend la fenêtre propre, poste **une
seule fois**, et rend le run id. `A` = base, `B` = stackop.

```sh
python3 scripts/xbox-submit-clean.py gta-45a878b1ab9b-e3b0c4   # A1
python3 scripts/xbox-submit-clean.py gta-7a8206902f6f-e3b0c4   # B1
python3 scripts/xbox-submit-clean.py gta-24e55e60f3a0-e3b0c4   # B2
python3 scripts/xbox-submit-clean.py gta-3effa21d71a8-e3b0c4   # A2
python3 scripts/xbox-submit-clean.py gta-<base3>-e3b0c4        # A3
python3 scripts/xbox-submit-clean.py gta-<stackop4>-e3b0c4     # B3
```

**Répond** : `fenetre PROPRE au POST` puis `run id : run-…`, l'heure et l'état
de la console au moment du POST. Journal : `/tmp/opencode/submits.log`.

| issue | décision |
|---|---|
| code 0 + `run id` | noter l'id dans le tableau B6, attendre le terminal |
| code 1, `fenetre SALE` jusqu'au plafond | la console est occupée (lego) : **rien n'a été soumis**, relancer plus tard |
| code 1, `POST refusé` | lire la raison : `409` = build-id déjà consommé → prendre la réplique suivante, **jamais de retry** |
| code 4 | Forge injoignable : vérifier `$FORGE_URL`, ne pas contourner |

### B4 — Verdict de chaque run

```sh
python3 scripts/xbox-verdict.py <run_id> --window 180 --content-band 950-1150
```

**Répond** : `MESURE n=… p50=… >=50/min=… >=60/min=…`, puis
`CONTENU draws/img med=… | bande 950-1150 draws : retenu X % des images
p50=… p95=…`, puis `COUT … ms/400 draws = … us/draw`, puis l'OSD et
`VERDICT`.

| issue | décision |
|---|---|
| `retenu ≥ 20 %` | le run compte : garder `p50` en bande et `us/draw` |
| `retenu < 20 %` | **run non interprétable** (base B était à 11,4 %) : le remplacer par un autre id, ne pas le compter |
| `bande IGNOREE : courbe draws absente` | mesure brute seulement : ne pas conclure en bande |
| `device_lost` / pas de monde atteint | jeter le run |
| `>=60/min` dans la bande | **ignorer** (règle 3) |

### B5 — L'ABAB (IC 95 %)

```sh
python3 scripts/xbox-abab.py \
  --base <A1>,<A2>,<A3> --variant <B1>,<B2>,<B3> --content
```

**Répond** : moyenne, σ, IC 95 % par bras, écart apparié variante−base avec son
IC, `us/draw` et `% gardé` par bras, puis
`VERDICT gain demontre — …` ou `VERDICT indetermine — … ; il manque X runs par
bras`.

**Attendu** : `p50 bande` base ≈ 40,1, stackop ≈ 36,6 → écart ≈ −3,5 ms.

| issue | décision |
|---|---|
| `gain demontre` et écart ≤ −3 ms | `stackop` devient la **référence figée** ; on peut passer au chantier bilatéral (bindless + draws) |
| `gain demontre` mais `us/draw` du bras stackop **non** inférieur | le gain est du **contenu**, pas du code : rejeter |
| `indetermine` | **ne pas figer** `stackop` comme « meilleur fidèle » : la référence livrable reste la base. Soit ajouter les X runs annoncés, soit clore l'axe instruction |
| `2 un run est inexploitable` (code 2) | relancer l'analyse sans le run fautif, et lire le `X` avant de dépenser des runs |

### B6 — Tableau à remplir (le seul état qui compte)

| rôle | build-id | run id | p50 brut | p50 bande | % gardé | µs/draw |
|---|---|---|---:|---:|---:|---:|
| A1 | `45a878b1ab9b` | | | | | |
| B1 | `7a8206902f6f` | | | | | |
| B2 | `24e55e60f3a0` | | | | | |
| A2 | `3effa21d71a8` | | | | | |
| A3 | | | | | | |
| B3 | | | | | | |

---

# Bloc C — les hypothèses restantes

### C1 — `hle-census` : les hooks servent-ils ? (run **déjà en file**)

`census` `gta-774f62f9d6a4` est `queued` depuis 00 h 10 — **ne pas resoumettre**.
Run : `run-1797207041738254375-389652`.

```sh
python3 scripts/xbox-verdict.py run-1797207041738254375-389652 --window 180 --content-band 950-1150
grep -E 'hle: memmove' /tmp/opencode/logs/run-1797207041738254375-389652.log | tail -3
```

**Répond** : `hle: memmove served=… fallback=… bytes=… avg_n=… | ringfast
served=… fallback=… words=…`, publiée toutes les 5 s.

| issue | décision |
|---|---|
| `served < 10 000` sur 400 s | le hook ne peut pas rendre 2,7 ms (≈ 6,7 ns/appel) : **hook inerte, axe `memmove` définitivement clos** |
| `served > 100 000`, `fallback < 1 %` | le hook sert : il ne reste que le **coût/appel** à mesurer ; le gain nul de la nuit n'est pas un artefact de hook |
| `fallback` élevé | recouvrement inversé, plage non mappée ou fin d'anneau : **pas un gain**, corriger avant de mesurer |
| `ringfast words` ne croît pas avec `served` | le chemin rapide ne sert pas : `ringfast` (−1,4 ms annoncé) est à jeter |

Lecture complémentaire : `avg_n = bytes/served` doit coller à une taille de copie
plausible ; un `avg_n` de quelques octets signerait des appels triviaux.

### C2 — `SSBO` : 0,3–1,5 ms ? (run **déjà en file**)

`ssbo` `gta-9ee67092f597` est `queued` depuis 00 h 10 — **ne pas resoumettre**.
Run : `run-1797207041242099152-389652`. Le build est sur la base vanilla
`76ae9448` : son bras A est la base, pas `stackop`.

```sh
python3 scripts/xbox-verdict.py run-1797207041242099152-389652 --window 180 --content-band 950-1150
python3 scripts/xbox-submit-clean.py gta-3effa21d71a8-e3b0c4      # bras A, même créneau
python3 scripts/xbox-verdict.py <run_base> --window 180 --content-band 950-1150
```

**Attendu** : `us/draw` en baisse de 0,5 à 2 µs (moins d'écritures ring,
`write_bytes −49 %` hors console), `p50` en bande −0,3 à −1,5 ms.

| issue | décision |
|---|---|
| `us/draw` baisse **et** p50 en bande −0,3 à −1,5 ms | garder : c'est un levier **FIFO** qui allège aussi la trame ; à empiler avec un levier PPU |
| `us/draw` baisse mais p50 plat | **neutralisation à deux étages**, exactement ce que prédit `MODELE-TRAME` : utilisable **seulement** dans un couple bilatéral, jamais seul, et il ne compte pas au budget |
| rien ne bouge | `BG_CACHE=1` est déjà forcé par `uwp_entry` : la réutilisation des bind groups n'est pas le coût. **Clore `SSBO`** |

Attention : `PS3BASE_SSBO=0` ne se pose pas plus que `CULL_FRACTION` (même
tableau des quatre canaux fermés) et n'est pas dans `features:` de ce build :
si `SSBO` n'apparaît pas dans la ligne `features:`, le bras n'existe pas et le
run est **indéterminé**. L'A/B « même DLL / env différent » est **impossible sur
Xbox** ; l'A/B ci-dessus est builds différents mais même arbre de base, ce qui
suffit pour un coût par draw. Pour tester `SSBO` à OFF, il faut un binaire dont
le défaut est OFF (réglage cuit), pas une variable.

### C3 — `boot_menu` : le contenu est-il stationnaire ?

Seul scénario à contenu fixe (le worker n'y pousse aucun vpad). Il sert à deux
choses : une référence de coût par draw, et **le seul endroit où un coût visuel
peut être attribué**.

`gta-walk` n'est pas le scénario : soumission directe (pas de fenêtre propre
automatique, donc lire 0.1 d'abord).

```sh
python3 scripts/forge-client.py submit --game gta --scenario boot-menu \
  --build-id gta-45a878b1ab9b-e3b0c4 \
  --dll-path _candidates/gta/gta-45a878b1ab9b-e3b0c4.dll \
  --max-duration 240 --priority 0 --submitted-by perf-gta
```

Puis, sur le journal du run (`/tmp/opencode/logs/<run_id>.log`), les tranches de
30 s dans `[60 ; 180]` :

```sh
python3 - /tmp/opencode/logs/<run_id>.log <<'PY'
import re,sys
frames=[]; samp=[]
for line in open(sys.argv[1],errors='replace'):
    m=re.search(r'^\S+\s+([0-9.]+).*wgpu: submit\(frame\): enter',line)
    if m: frames.append(float(m.group(1)))
    m=re.search(r'^\S+\s+([0-9.]+).*drawprof2:.*per draw, (\d+) draws',line)
    if m: samp.append((float(m.group(1)),int(m.group(2))))
b={}
for (t0,d0),(t1,d1) in zip(samp,samp[1:]):
    if 60.0<=t0<180.0:
        n=sum(1 for t in frames if t0<t<=t1)
        if n and d1>d0: b.setdefault(int(t0//30)*30,[]).append((d1-d0)/n)
for k in sorted(b):
    v=b[k]; print(f"{k:3d}-{k+30:3d} s  draws/img {sum(v)/len(v):7.1f}  (n={len(v)})")
PY
```

**Attendu** : 4 tranches, `draws/img` à moins de 5 % les unes des autres.
**Protocole** : 3 runs par build-id — impossible avec un seul id (règle 5) ;
il faut 3 répliques `boot_menu` (⚠ BÂTIR, commits vides sur `76ae9448`, comme
B2). Avec 2 ids seulement, on a 2 points de dérive, pas une stationnarité.

| issue | décision |
|---|---|
| < 5 % entre tranches **et** entre runs | `boot_menu` devient la référence de coût par draw, et la scène de mesure du coût visuel |
| ≥ 5 % | pas stationnaire : **rester sur la bande de contenu** et cesser d'invoquer `boot_menu` |

**Coût visuel du culling — le seul protocole qui vaut** :

```sh
python3 scripts/xbox-visual-diff.py <run_boot_A> <run_boot_B> --shot shot-4.png   # bruit de base
python3 scripts/xbox-visual-diff.py <run_boot_A> <run_cull>  --shot shot-4.png   # écart
```

**Attendu** : bruit de base faible et stable à état figé ; l'écart cull − base
**au-delà de ce bruit** est le coût visuel imputable (`%` de pixels > tol 8 et
carte `diff-*.png`).

| issue | décision |
|---|---|
| écart ≈ bruit de base | le retrait est invisible : argument fort pour Maxime |
| écart > 93 points au-dessus du bruit | coût visuel réel, à montrer (carte) avant décision |
| diff sur deux captures de **fin de run `gta_walk`** | **ne rien conclure** : le bruit de base y est déjà de 86–93 %, la fenêtre utile (93–100) est vide |

---

# Ordre du matin

1. **0.1 → 0.2 → 0.3** (5 min). Console occupée par `lego` : continuer sans soumettre.
2. **A1** (5 min, gratuit) : le culling n'est pas armable par variable — aucun
   canal n'existe en console. Le build figé existe (`gta-2118a1502fdd`) :
   **A2** lit sa preuve sans dépenser de run.
3. **B1**, puis **B2** : lancer les 2 répliques manquantes à l'atelier — c'est le
   chemin critique, il faut le faire pendant que la console est occupée.
4. Dès que la console est libre : laisser finir **C1** et **C2** (déjà en file),
   les lire, puis **B3 → B5** (6 runs).
5. **A4** (cull figé contre stackop) une fois le couple prêt ; **C3** en dernier
   (il consomme des ids dont B a besoin).

# Ce qui n'est pas exécutable sans l'atelier `ps3-build-gta`

- **B2** : 1 réplique base + 1 réplique stackop (commits vides).
- **C3** : 3 répliques `boot_menu` pour les 3 runs du protocole.

Tout réglage à essayer doit passer par l'atelier : il n'y a **aucun** moyen de
poser une variable sur la console (règle 7). A3 (build figé à 25 %) est **fait**.
Sans l'atelier : B se lit en n = 2 comme un signe, C3 est abandonné, et aucune
nouvelle variante ne peut être ouverte. Le reste (0, A1, A2, A4 sur le build
figé, B3-B5 avec 2+2, C1, C2) s'exécute tel quel.
