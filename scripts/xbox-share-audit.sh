#!/usr/bin/env bash
# xbox-share-audit.sh — audit lecture seule du partage xbox-dev, en flux.
# Aucune écriture, aucun fichier temporaire binaire, aucun serveur HTTP.
# Lance avant chaque session (GTA, LEGO, forge) : refuser de démarrer
# si le code de retour n'est pas 0 (voir docs/perf/SHARE-AUDIT.md).
#
# Usage : xbox-share-audit.sh [--json] [--help]
#   défaut : tableau lisible sur stdout. --json : un objet JSON sur stdout.
# Env : SMB_AUTH (défaut /root/.config/xbox-smb-rw.auth ; repli /root/.xbox-smb)
#       Si illisible ou absente : échec propre AVANT le moindre contact,
#       aucun mot de passe demandé — script utilisable par n'importe qui.
#       XBHF_REF_DLL_MD5 XBHF_REF_DLL_SIZE XBHF_REF_GROVE_MD5 XBHF_REF_GROVE_SIZE
#       (dépôt et test uniquement : valeurs factices pour un partage local)
# Codes : 0 conforme ; 2 fichier manquant ou illisible ; 3 Grove.exe
#         différent de la référence ou GROVE-DIRTY.txt présent.
#         La dll n'est pas sanctionnée : affichée (tailles + « ref » ou
#         « autre DLL ») car une session change légitimement de DLL.
set -uo pipefail
export LC_ALL=C

JSON=0
while [ $# -gt 0 ]; do
    case "$1" in
        --json) JSON=1 ;;
        -h|--help) awk 'NR==1{next} /^#/{sub(/^# ?/,""); print; next} {exit}' "$0"; exit 0 ;;
        *) echo "option inconnue: $1 (voir --help)" >&2; exit 2 ;;
    esac
    shift
done

SHARE="${SHARE:-//192.168.100.100/xbox-dev}"
XBHF_REF_DLL_MD5="${XBHF_REF_DLL_MD5:-c36ba73beeb2ce327c031a3249c4a6ff}"
XBHF_REF_DLL_SIZE="${XBHF_REF_DLL_SIZE:-69076418}"
XBHF_REF_GROVE_MD5="${XBHF_REF_GROVE_MD5:-8014db23349261421a3bf6720441d8f1}"
XBHF_REF_GROVE_SIZE="${XBHF_REF_GROVE_SIZE:-295424}"

# auth : jamais interactive — si la valeur est illisible, échec propre avant contact.
if [ -n "${SMB_AUTH:-}" ]; then
    [ -r "$SMB_AUTH" ] || { echo "xbox-share-audit: SMB_AUTH illisible: $SMB_AUTH" >&2; exit 2; }
else
    SMB_AUTH=/root/.config/xbox-smb-rw.auth
    [ -r "$SMB_AUTH" ] || SMB_AUTH=/root/.xbox-smb
    [ -r "$SMB_AUTH" ] || {
        echo "xbox-share-audit: auth SMB absente (ni SMB_AUTH, ni /root/.config/xbox-smb-rw.auth, ni /root/.xbox-smb)" >&2
        exit 2
    }
fi
command -v smbclient >/dev/null || { echo "xbox-share-audit: smbclient absent du PATH" >&2; exit 2; }

# flux md5 + taille : `get /dev/stdout`, aucune écriture, aucune copie locale.
flux_md5_size() { # $1=partage $2=sous-dossier $3=fichier -> stdout "<md5> <size>" ; ≠0 si illisible
    local md5 size n=0
    for n in 1 2 3; do
        md5=$(timeout 240 smbclient -A "$SMB_AUTH" "$1" -D "$2" -c "get $3 /dev/stdout" 2>/dev/null \
              </dev/null | md5sum 2>/dev/null | awk '{print $1}')
        size=$(timeout 60 smbclient -A "$SMB_AUTH" "$1" -D "$2" -c "ls" 2>/dev/null \
              </dev/null | awk -v f="$3" 'tolower($1)==tolower(f) { for (i=1;i<=NF;i++) if ($i ~ /^[0-9]+$/) { print $i; exit } }')
        if [ -n "${md5:-}" ] && [ "${#md5}" -eq 32 ] && [ -n "${size:-}" ]; then
            printf '%s %s\n' "$md5" "$size"; return 0
        fi
        sleep 2
    done
    return 1
}

DIRTY_PRESENT=0
check_dirty() { # $1=share $2=dir -> 0 si marqueur trouvé (code 3), 1 si absent
    if timeout 30 smbclient -A "$SMB_AUTH" "$1" -D "$2" -c "ls GROVE-DIRTY.txt" 2>/dev/null \
         </dev/null | grep -qi 'GROVE-DIRTY\.txt'; then
        DIRTY_PRESENT=1; return 0
    fi
    return 1
}

# packages vérifiés : gta-unif (local.privategrove.unif), lego-unif et, s'il
# est exposé, le paquet local.privategrove.shell (sous-dossier racine de même
# nom sur le dataset — jamais touché, lecture seule).
PKGS=( "gta-unif|local.privategrove.unif" "lego-unif|lego-unif" )
API_ROOT=""
{
    API_ROOT=$(timeout 60 smbclient -A "$SMB_AUTH" "$SHARE" -D / -c "dir" 2>/dev/null \
             </dev/null | awk '{print $1}' | tr -d '\r' || true)
}
API_ROOT_CLEARED=$(printf '%s' "$API_ROOT" | tr '\n\t' '  ')
case " $API_ROOT_CLEARED " in *" local.privategrove.shell "*) PKGS+=( "local.privategrove.shell|local.privategrove.shell" ) ;; esac

RC=0
ROWS=""     # lignes TSV : pkg \t file \t md5 \t size \t status \t ref
if [ "$JSON" = 0 ]; then echo "Partage $SHARE — audit en flux (lecture seule)"; fi
for entry in "${PKGS[@]}"; do
    pkg="${entry%%|*}"; ident="${entry#*|}"
    for file in ps3base_uwp.dll Grove.exe; do
        if ! res=$(flux_md5_size "$SHARE" "$pkg" "$file"); then
            [ "$RC" = 0 ] && RC=2
            ROWS+="$pkg"$'\t'"$file"$'\t'"-"$'\t'"-"$'\t'"MISSING"$'\t'"-"$'\n'
            if [ "$JSON" = 0 ]; then printf '  %-24s %-16s %s\n' "$pkg" "$file" "MANQUANT" >&2; fi
            continue
        fi
        md5="${res%% *}"; size="${res#* }"
        if [ "$file" = ps3base_uwp.dll ]; then
            if [ "$md5" = "$XBHF_REF_DLL_MD5" ]; then st="REF-GTA(c36ba73b)"; else st="AUTRE-DLL"; fi
            ref="${XBHF_REF_DLL_MD5:0:12}…/${XBHF_REF_DLL_SIZE}"
        else
            if [ "$md5" = "$XBHF_REF_GROVE_MD5" ] && [ "$size" = "$XBHF_REF_GROVE_SIZE" ]; then
                st="OK-REF"
            else
                st="DIFFERE"; RC=3
            fi
            ref="${XBHF_REF_GROVE_MD5:0:12}…/${XBHF_REF_GROVE_SIZE}"
        fi
        ROWS+="$pkg"$'\t'"$file"$'\t'"$md5"$'\t'"$size"$'\t'"$st"$'\t'"$ref"$'\n'
        [ "$JSON" = 0 ] && printf '  %-24s %-16s %s %s %s\n' "$pkg" "$file" "$md5" "$size" "$st" >&2
    done
    if check_dirty "$SHARE" "$pkg"; then
        RC=3
        ROWS+="$pkg"$'\t'"GROVE-DIRTY.txt"$'\t'"-"$'\t'"-"$'\t'"DIRTY"$'\t'"-"$'\n'
        if [ "$JSON" = 0 ]; then printf '  %-24s %-16s %s\n' "$pkg" "GROVE-DIRTY.txt" "DIRTY" >&2; fi
    fi
done

if [ "$JSON" = 1 ]; then
    printf '{"share":"%s","code":%d,"checks":[%s]}\n' "$SHARE" "$RC" \
        "$(printf '%s' "$ROWS" | awk -F'\t' '{ if($0!="") printf "%s{\"pkg\":\"%s\",\"file\":\"%s\",\"md5\":\"%s\",\"size\":\"%s\",\"status\":\"%s\",\"ref\":\"%s\"}", (NR>1?",":""), $1, $2, $3, $4, $5, $6 }')"
else
    printf '%-28s %-18s %-34s %-12s %s\n' "PAQUET / fichier" "" "md5 (flux)" "taille(o)" "statut"
    printf '%s\n' "$ROWS" | while IFS=$'\t' read -r pkg file md5 size st ref; do
        printf '%-28s %-18s %-34s %-12s %s (ref %s)\n' "$pkg" "$file" "$md5" "$size" "$st" "$ref"
    done
    case "$RC" in
        0) echo "CONFORME (exit 0)" ;;
        2) echo "Fichier manquant ou illisible (exit 2)" >&2 ;;
        3) echo "Grove.exe différent ou marqueur DIRTY (exit 3)" >&2 ;;
    esac
fi
exit "$RC"
