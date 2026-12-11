# Méthode « partage réseau » : enregistrer Grove depuis SMB

> **RÈGLE ABSOLUE.** `local.privategrove.shell` (« Grove shell », 0.8.282.0) est la
> référence qui marche : **aucune mise à jour, aucune désinstallation, aucune écriture
> dans son `LocalState`, aucun lancement par un agent**. Tous les essais se font
> uniquement sur `local.privategrove.unif` (« GTA unifié »), depuis le partage
> `\\192.168.100.100\xbox-dev\gta-unif`. Un essai = remplacer `ps3base_uwp.dll` dans ce
> partage, puis relancer ce paquet-là. Cette règle va en tête de chaque prompt de
> sous-agent qui touche la console.

But : itérer sur `ps3base_uwp.dll` sans pack, sans signature, sans installation.
Un essai = remplacer la DLL dans le partage, relancer. Rien d'autre.

## 1. Le partage

```
\\192.168.100.100\xbox-dev\gta-unif
```

Dataset `tank/xbox-dev`, 3,2 To libres. Compte SMB : `xboxdev`.
Le mot de passe n'est **jamais** écrit ici ni dans un log : il est lu dans
`/root/.xbox-smb` (format `user:motdepasse`) au moment de l'appel.

La console ne s'authentifie **que** si le nom d'utilisateur est qualifié :
`truenas\xboxdev`. Avec `xboxdev` seul elle tente une connexion anonyme et
échoue (mesuré). En JSON, le backslash se double : `"truenas\\xboxdev"`.

## 2. Mise en page « loose »

Le dossier visé doit contenir `AppxManifest.xml` **à sa racine**, plus le
payload dépaqueté. C'est le manifeste qui porte l'identité :

```xml
<Identity Name="local.privategrove.unif" Publisher="CN=PrivateGrove"
          Version="0.1.0.0" ProcessorArchitecture="x64" />
...
<uap:VisualElements DisplayName="GTA unifié" ... />
```

Fichiers attendus à côté du manifeste :

```
AppxManifest.xml           1270      identité local.privategrove.unif, « GTA unifié »
Grove.exe                  295424    la coquille (identique au paquet 0.8.282)
ps3base_uwp.dll            69…       LA DLL À REMPLACER À CHAQUE ESSAI
wgpu_native.dll            6415872
libstdc++-6.dll            26390974
libgcc_s_seh-1.dll         954773
libwinpthread-1.dll        325114
probe_mingw.dll            217118
Assets\icon.png            555
```

Piège : dans le `.msix`, la CRT est stockée sous le nom percent-encodé
`libstdc%2B%2B-6.dll`. En loose, il faut la renommer `libstdc++-6.dll`, sinon
`Grove.exe` ne la charge pas.

Ne **pas** copier `AppxBlockMap.xml`, `AppxSignature.p7x`, `[Content_Types].xml`
ni `MANIFEST.txt` : ils décrivent un paquet signé et deviennent faux dès que la
DLL change.

Vérification après dépôt (smbclient) :

```sh
smbclient -A <cred> //192.168.100.100/xbox-dev -D gta-unif -c 'ls'
```

## 3. Enregistrement (une seule fois par identité)

`POST /api/app/packagemanager/networkapp`, CSRF en cookie **et** en en-tête :

```sh
curl -sk -c jar -b jar \
  -H "X-CSRF-Token: $TOK" -H 'Expect:' \
  -H 'Content-Type: application/json' --http1.1 \
  --data @reg.json \
  "https://192.168.100.6:11443/api/app/packagemanager/networkapp"
```

`reg.json` :

```json
{
  "mainpackage": {
    "networkshare": "\\\\192.168.100.100\\xbox-dev\\gta-unif",
    "username": "truenas\\xboxdev",
    "password": "<lu dans /root/.xbox-smb>"
  }
}
```

Réponses mesurées : `202 {"Reason":"Deploy request accepted and being processed"}`,
puis `GET /api/app/packagemanager/state` → `"Success": true`.

Erreur `8D160185` : le dossier visé n'a pas d'`AppxManifest.xml` à sa racine.
Elle disparaît dès que la mise en page est en place.

Identité distincte = coexistence : `local.privategrove.unif` a sa propre famille
donc son propre `LocalState`, et ne touche jamais `local.privategrove.shell`.
Ne **jamais** réutiliser le nom `local.privategrove.shell` avec une version
supérieure : Windows traite cela comme une mise à jour et **remplace** le paquet
existant (mesuré : 0.8.283 avait effacé 0.8.282 et ses données).

## 4. La boucle d'essai

```sh
# 1. remplacer la DLL dans le partage
smbclient -A <cred> //192.168.100.100/xbox-dev -D gta-unif \
  -c 'put ps3base_uwp.dll ps3base_uwp.dll'
# 2. relancer l'app depuis le portail
curl ... -H 'Content-Length: 0' -X POST \
  "https://192.168.100.6:11443/api/taskmanager/app?appid=$(printf %s \
   'local.privategrove.unif_6w2t429x7kbpe!App' | base64 -w0)"
```

Pas de pack, pas de signature, pas de désinstallation.

## 5. Données du jeu : le `LocalState` doit exister d'abord

Mesuré le 2026-12-11 sur `local.privategrove.unif_0.1.0.0` :

| appel | résultat |
|---|---|
| `GET files?knownfolderid=LocalAppData&packagefullname=<unif>&path=\LocalState` | 200, `Items: []` |
| `POST folder?...&path=\LocalState&newfoldername=disc` | **200 avec corps vide, aucun dossier créé** |
| `POST file?...&path=\LocalState&filename=t.txt` | **500** « The system cannot find the path specified » / « File move failed » |
| même `POST folder` sous `knownfolderid=DevelopmentFiles` | 200, dossier `probe` **créé** |

Donc l'API est vivante ; c'est le conteneur `LocalAppData` de ce paquet qui
n'existe pas sur disque. Cause : le paquet est enregistré pour
`XBOX\DefaultAccount` **seulement**, alors que `LocalAppData` se résout sous
`XBOX\UserMgr0` (l'utilisateur du portail). Le paquet 0.8.282, lui, porte
`RegisteredUsers: [DefaultAccount, UserMgr0]` — il a été lancé une fois depuis
le dashboard, et c'est ce lancement qui inscrit l'utilisateur et crée le
conteneur (`make_tree()` y écrit ensuite l'arbre).

Conclusion opérationnelle : **un premier lancement est obligatoire** avant de
pouvoir téléverser quoi que ce soit dans `LocalState`. Ce lancement est noir par
construction (conteneur vide), ce n'est pas un essai de jeu.

Une fois le conteneur créé, les dossiers se créent avec le bon nom de champ
(`newfoldername`, pas `folder`) et les fichiers se téléversent :
`POST /api/filesystem/apps/file?...&path=\LocalState\disc\PS3_GAME\USRDIR&filename=<nom>`
en multipart, `--http1.1 -H 'Expect:'`, CSRF en cookie et en en-tête.

Contenu attendu (2,22 Go) :

```
LocalState\bin\gta\EBOOT.elf                     8 111 224
LocalState\out-gta\gen\reloc\lib*.elf (8) + manifest.json   1 149 161
LocalState\disc\PS3_GAME\PARAM.SFO / ICON0.PNG   1 040 / 17 092
LocalState\disc\PS3_GAME\USRDIR\                 9 fichiers, 2 208 233 353
```
