# BUILD-ID-CHECK

Aucun run : flux SMB `xbox-dev/_candidates/gta/`, `strings` + md5 relus.

## DLL

Bloc adjacent exact (`LOG_INFO("build","id %s",PS3BASE_BUILD_ID)`) :

`<id>\0unversioned\0-dirty\0id %s\0build\0ID UNVERSIONED`

| DLL | `strings` | md5 relu |
|---|---|---|
| `frames-hist-vb2-0838` | ×1 | `bcd3b1ae…9c431e589` |
| `mirror-vb2-0902` | ×1 | `c6500682…bfbba4` |

Conformes aux JSON compagnons. `build: id ` n'est pas littéral : construit à l'exécution (`build` + `id %s`) — format normal du préflight (ancre exacte).

## Logs

40/40 `xbox-proof/sessions/*/*/ps3base.log` : ligne 1 `build: id <X>`, t≤0,182 s, un seul id. L'extracteur Forge (`real.rs:982`) lit ce format ; fenêtre 20 s très large.

## Verdict

**OUI, les deux passent.** Condition : `spec.build_id` = id compilé exact. Aucun renommage ni rebuild.
