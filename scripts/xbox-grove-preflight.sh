#!/usr/bin/env bash
# xbox-grove-preflight.sh — préflight md5 de Grove.exe (gta-unif uniquement).
# Source (`.`) par les sessions Xbox GTA, sur le patron de
# xbox-turn-guard.sh : résolution à côté du script de session, repli
# /root/Dev/ps3/xbox-proof/scripts/. Aucun contact réseau par lui-même :
# les fonctions appellent smbclient (lecture en flux) et say/alarm de
# l'appelant. Voir docs/perf/GROVE-EXE-PREFLIGHT.md.
#
# Règle : gta-unif/Grove.exe doit valoir GROVE_REF_MD5 (8014db23…, 295424 o)
# avant la première manche et après la dernière, preuve par md5 relu en
# flux — même exigence que pour la DLL. Tout écart (md5 différent, taille
# différente, fichier illisible, marqueur GROVE-DIRTY.txt présent) écrit
# le marqueur durable gta-unif/GROVE-DIRTY.txt et rend 3 (sortie 3) ;
# le mode --presentmode (option explicite, désactivé par défaut) autorise
# pendant la session la coquille candidate GROVE_PM_MD5 seule, déployée et
# restaurée par grove_pm_deploy/grove_pm_restore, bornée à SHARE_DIR=gta-unif.
# Interdits : lego-unif, paquet local.privategrove.shell (GTA 0.8.282).
# Fonctionne aussi en test local avec GROVE_LOCAL_DIR (sans SMB) :
# le test passe une fonction grove_read_md5 factice, cf. test_grove_preflight.
#
# Variables définies ici (surchageables par l'appelant avant `.`) :
#   GROVE_REF_MD5 GROVE_REF_SIZE GROVE_PM_MD5 GROVE_PM_SIZE
#   GROVE_SHARE_DIR (défaut gta-unif) GROVE_DIRTY_FILE GROVE_LOCAL_DIR
#   GROVE_MD5 GROVE_SIZE GROVE_TOUCHED GROVE_CHANGED
# Env applicables : GROVE_PRESENTMODE=0|1 (--presentmode=0|1), GROVE_ORIG
#   (sauvegarde d'origine hors partage, défaut artifacts/gta/Grove.exe.orig-8014db23)
GROVE_REF_MD5=${GROVE_REF_MD5:-8014db23349261421a3bf6720441d8f1}
GROVE_REF_SIZE=${GROVE_REF_SIZE:-295424}
# (test local : GROVE_LOCAL_DIR + GROVE_REF_* factices → taille lue ignorée si GROVE_REF_MD5 factice)
GROVE_PM_MD5=${GROVE_PM_MD5:-fa0ce0c4def14dcd971fc8a228b050e7}
GROVE_PM_SIZE=${GROVE_PM_SIZE:-296960}
export GROVE_REF_MD5 GROVE_REF_SIZE GROVE_PM_MD5 GROVE_PM_SIZE
GROVE_PRESENTMODE=${GROVE_PRESENTMODE:-0}
case "${GROVE_PRESENTMODE:-0}" in
    0|1) ;;
    *) echo "REFUS: GROVE_PRESENTMODE invalide: '$GROVE_PRESENTMODE' (0 ou 1 attendu)" >&2; exit 2 ;;
esac
GROVE_PRESENTMODE_EXE=${GROVE_PRESENTMODE_EXE:-smb:_candidates/gta/Grove-presentmode-0012.exe}
GROVE_PRESENTMODE_DLL=${GROVE_PRESENTMODE_DLL:-}
GROVE_SHARE_DIR=${GROVE_SHARE_DIR:-gta-unif}
GROVE_DIRTY_FILE=${GROVE_DIRTY_FILE:-$GROVE_SHARE_DIR/GROVE-DIRTY.txt}
GROVE_ORIG=${GROVE_ORIG:-/root/Dev/ps3/artifacts/gta/Grove.exe.orig-8014db23}
GROVE_LOCAL_DIR=${GROVE_LOCAL_DIR:-}
GROVE_MD5=""; GROVE_SIZE=""; GROVE_TOUCHED=0; GROVE_CHANGED=0

# refus immédiat si le partage/paquet n'est pas gta-unif : presentmode et
# le marqueur n'existent que sur gta-unif (toute autre valeur = refus).
grove_require_gta() {
    case "${SHARE_DIR:-$GROVE_SHARE_DIR}" in
        gta-unif) ;;
        *) echo "REFUS: préflight Grove.exe borné à gta-unif (reçu: SHARE_DIR='${SHARE_DIR:-$GROVE_SHARE_DIR}') — interdit: lego-unif, paquet local.privategrove.shell (GTA 0.8.282); aucun contact" >&2; return 2 ;;
    esac
    case "${PFN:-local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe}" in
        local.privategrove.unif*) ;;
        *) echo "REFUS: préflight Grove.exe borné au paquet local.privategrove.unif (reçu PFN='${PFN:-<vide>}') — interdit: lego-unif, paquet local.privategrove.shell (GTA 0.8.282); aucun contact" >&2; return 2 ;;
    esac
    if [ "${GROVE_PRESENTMODE:-0}" = 1 ] && [ -z "${GROVE_PRESENTMODE_EXE:-}" ]; then
        echo "REFUS: --presentmode sans coquille candidate (GROVE_PRESENTMODE_EXE vide) — candidate scellée requise ; aucun contact" >&2; return 2
    fi
    return 0
}

# md5 + taille de Grove.exe du partage, relus en flux : aucun fichier
# local, aucune copie du binaire. Pose GROVE_MD5/GROVE_SIZE ; ≠0 si
# illisible sur les 3 tentatives. GROVE_LOCAL_DIR (test, sans SMB) :
# lit $GROVE_LOCAL_DIR/Grove.exe sur disque.
grove_read_md5() {
    local i got sz
    if [ -n "${GROVE_LOCAL_DIR:-}" ]; then
        [ -r "$GROVE_LOCAL_DIR/Grove.exe" ] || return 1
        GROVE_MD5=$(md5sum -- "$GROVE_LOCAL_DIR/Grove.exe" 2>/dev/null | cut -d' ' -f1)
        GROVE_SIZE=$(stat -c %s -- "$GROVE_LOCAL_DIR/Grove.exe" 2>/dev/null || true)
        [ -n "$GROVE_MD5" ] && [ "${#GROVE_MD5}" -eq 32 ]
        return $?
    fi
    for i in 1 2 3; do
        got=$(timeout 60 smbclient -A "$SMB_AUTH" "$SHARE" -D "$GROVE_SHARE_DIR" \
                -c "get Grove.exe /dev/stdout" 2>/dev/null </dev/null \
            | md5sum 2>/dev/null | awk '{print $1}')
        sz=$(timeout 60 smbclient -A "$SMB_AUTH" "$SHARE" -D "$GROVE_SHARE_DIR" \
                -c "ls Grove.exe" 2>/dev/null </dev/null \
            | awk '/Grove\.exe/ { for (j=1;j<=NF;j++) if ($j ~ /^[0-9]+$/) { print $j; exit } }')
        if [ -n "${got:-}" ] && [ "${#got}" -eq 32 ] && [ -n "${sz:-}" ]; then
            GROVE_MD5="$got"; GROVE_SIZE="$sz"; return 0
        fi
        sleep 2
    done
    GROVE_MD5=""; GROVE_SIZE=""; return 1
}

# marqueur présent ? ($GROVE_DIRTY_FILE dans le partage ; test local :
# fichier $GROVE_LOCAL_DIR/GROVE-DIRTY.txt). 0 = présent, 1 = absent.
grove_dirty_present() {
    if [ -n "${GROVE_LOCAL_DIR:-}" ]; then
        [ -f "$GROVE_LOCAL_DIR/GROVE-DIRTY.txt" ]
        return $?
    fi
    timeout 30 smbclient -A "$SMB_AUTH" "$SHARE" -D "$GROVE_SHARE_DIR" \
        -c "ls GROVE-DIRTY.txt" 2>/dev/null </dev/null | grep -qi 'GROVE-DIRTY\.txt'
}

# écrit le marqueur durable (meilleur effort ; alarm/say de l'appelant).
grove_mark_dirty() { # $1=phase $2=détail
    local phase="${1:-check}" detail="${2:-}"
    if [ -n "${GROVE_LOCAL_DIR:-}" ]; then
        printf 'gta-unif/Grove.exe dirty (%s) — %s md5_ref=%s\n' \
            "$phase" "$detail" "$GROVE_REF_MD5" > "$GROVE_LOCAL_DIR/GROVE-DIRTY.txt" 2>/dev/null || true
    else
        printf 'gta-unif/Grove.exe dirty (%s) — %s md5_ref=%s\n' \
            "$phase" "$detail" "$GROVE_REF_MD5" \
          | timeout 60 smbclient -A "$SMB_AUTH" "$SHARE" -D "$GROVE_SHARE_DIR" \
              -c "put /dev/stdin GROVE-DIRTY.txt" >/dev/null 2>&1 || true
    fi
    if command -v alarm >/dev/null 2>&1; then
        alarm "Grove.exe modifié/non restauré — partage dirty (phase=$phase, $detail) — GROVE-DIRTY.txt déposé, aucune session"
    else
        echo "ALARME: Grove.exe modifié/non restauré — partage dirty (phase=$phase, $detail)" >&2
    fi
}

# contrôle d'un état attendu : $1=phases $2=md5 attendu $3=taille attendue
# $4=libellé. 0 si md5+taille relus conformes ; sinon : marqueur dirty
# posé et retour 3 (le serveur appelle exit 3 — le trap re-contrôle).
_grove_check_state() {
    local phase="$1" want_md5="$2" want_size="$3" label="$4"
    grove_read_md5 || {
        grove_mark_dirty "$phase" "Grove.exe illisible en flux (md5=$label attendu $want_md5)"
        return 3
    }
    if [ "$GROVE_MD5" != "$want_md5" ] || { [ -z "${GROVE_LOCAL_DIR:-}" ] && [ "${GROVE_SIZE:-}" != "$want_size" ]; }; then
        grove_mark_dirty "$phase" "Grove.exe modifié/non restauré — md5=$GROVE_MD5 taille=${GROVE_SIZE:-?} (attendu $label md5=$want_md5 taille=$want_size)"
        return 3
    fi
    return 0
}

# préflight avant la première manche : la coquille OFFICIELLE est toujours
# exigée au départ (même en --presentmode : le déploiement suit) ; le
# marqueur dirty présent refuse aussi (la coquille a déjà divergé).
# $1=phase (défaut preflight) ; 0 = conforme, 3 = dirty (marqueur posé),
# 2 = partage/paquet hors gta-unif (refus avant contact).
grove_preflight_check() {
    local phase="${1:-preflight}"
    grove_require_gta || return 2
    if grove_dirty_present; then
        grove_mark_dirty "$phase" "marqueur GROVE-DIRTY.txt déjà présent (partage dirty)"
        return 3
    fi
    _grove_check_state "$phase" "$GROVE_REF_MD5" "$GROVE_REF_SIZE" "officielle"
}

# contrôle de fin (après la dernière manche) : même exigence. En mode
# presentmode et EXE touché, restaure d'abord puis exige l'officielle.
grove_final_check() {
    local phase="${1:-final}"
    grove_require_gta || return 2
    if [ "${GROVE_PRESENTMODE:-0}" = 1 ] && [ "${GROVE_TOUCHED:-0}" = 1 ]; then
        grove_pm_restore || return 3
    fi
    _grove_check_state "$phase" "$GROVE_REF_MD5" "$GROVE_REF_SIZE" "officielle"
}

# ---- presentmode : déploiement / restauration de la coquille candidate ---
# Source candidate : $GROVE_PRESENTMODE_EXE (chemin local durable ou smb:).
# Sauvegarde d'origine = $GROVE_ORIG (hors partage, md5 prouvé == REF avant
# tout put). Restauration prouvée par md5 relu en flux ; échec ⇒ marqueur.
grove_pm_deploy() {
    grove_require_gta || return 2
    [ "${GROVE_PRESENTMODE:-0}" = 1 ] || return 2
    case "${GROVE_PRESENTMODE_EXE:-}" in
        '') echo "REFUS: --presentmode sans GROVE_PRESENTMODE_EXE (coquille candidate non désignée)" >&2; return 2 ;;
    esac
    # sauvegarde de l'origine AVANT tout put : si elle manquait, on la
    # récupère en flux depuis le partage (md5 prouvé == REF) vers
    # $GROVE_ORIG (durable, hors /tmp).
    if [ ! -r "$GROVE_ORIG" ]; then
        command -v say >/dev/null 2>&1 || say() { printf '%s\n' "$*"; }
        mkdir -p "$(dirname "$GROVE_ORIG")" 2>/dev/null || true
        timeout 60 smbclient -A "$SMB_AUTH" "$SHARE" -D "$GROVE_SHARE_DIR" \
            -c "get Grove.exe $GROVE_ORIG" >/dev/null 2>&1 || true
    fi
    if [ -r "$GROVE_ORIG" ]; then
        _orig_md5=$(md5sum -- "$GROVE_ORIG" 2>/dev/null | cut -d' ' -f1)
        _orig_ok=1; [ "$_orig_md5" = "$GROVE_REF_MD5" ] || _orig_ok=0
        [ "$(stat -c %s -- "$GROVE_ORIG" 2>/dev/null || echo 0)" = "$GROVE_REF_SIZE" ] || _orig_ok=0
    else
        _orig_ok=0
    fi
    [ "$_orig_ok" = 1 ] || {
        echo "REFUS: sauvegarde d'origine $GROVE_ORIG absente ou md5/taille ≠ référence $GROVE_REF_MD5/$GROVE_REF_SIZE — déploiement presentmode refusé (aucun put)" >&2
        return 2
    }
    GROVE_TOUCHED=1; GROVE_CHANGED=1
    case "$GROVE_PRESENTMODE_EXE" in
        smb:*)
            timeout 300 smbclient -A "$SMB_AUTH" "$SHARE" -D / \
                -c "get ${GROVE_PRESENTMODE_EXE#smb:} /dev/stdout" 2>/dev/null </dev/null \
            | timeout 300 smbclient -A "$SMB_AUTH" "$SHARE" -D "$GROVE_SHARE_DIR" \
                -c "put /dev/stdin Grove.exe" >/dev/null 2>&1 || {
                    grove_mark_dirty "presentmode-deploy" "put de la coquille candidate refusé"
                    return 3
                } ;;
        *)
            [ -r "$GROVE_PRESENTMODE_EXE" ] || {
                echo "REFUS: coquille candidate illisible: $GROVE_PRESENTMODE_EXE" >&2; return 2; }
            timeout 180 smbclient -A "$SMB_AUTH" "$SHARE" -D "$GROVE_SHARE_DIR" \
                -c "put $GROVE_PRESENTMODE_EXE Grove.exe" >/dev/null 2>&1 || {
                    grove_mark_dirty "presentmode-deploy" "put de la coquille candidate refusé"
                    return 3
                } ;;
    esac
    _grove_check_state "presentmode-deploy" "$GROVE_PM_MD5" "$GROVE_PM_SIZE" "candidate presentmode" || return 3
    return 0
}

grove_pm_restore() {
    grove_require_gta || return 2
    [ "${GROVE_TOUCHED:-0}" = 1 ] || return 0
    local i
    for i in 1 2 3; do
        if timeout 180 smbclient -A "$SMB_AUTH" "$SHARE" -D "$GROVE_SHARE_DIR" \
                -c "put $GROVE_ORIG Grove.exe" >/dev/null 2>&1; then
            if _grove_check_state "presentmode-restore" "$GROVE_REF_MD5" "$GROVE_REF_SIZE" "officielle"; then
                GROVE_TOUCHED=0; GROVE_CHANGED=1; return 0
            fi
        fi
        sleep 2
    done
    grove_mark_dirty "presentmode-restore" "restauration de Grove.exe NON prouvée (md5 relu=${GROVE_MD5:-?}) — partage dirty"
    return 3
}
