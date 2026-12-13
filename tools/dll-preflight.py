#!/usr/bin/env python3
"""dll-preflight.py — contrôle pré-session d'une DLL ps3base_uwp.

Usage : dll-preflight.py [--profile gta|lego] [--grove-md5 <md5>]
        [--share <chemin>] <dll>

Option Grove.exe (gta-unif uniquement, docs/perf/GROVE-EXE-PREFLIGHT.md) :
`--grove-md5 <attendu>` (défaut `8014db23349261421a3bf6720441d8f1`,
295 424 o) et `--share <chemin>` : relit `<chemin>/Grove.exe` en flux et
refuse (exit 1) si le md5 diffère — message « Grove.exe modifié/non
restauré — partage dirty ». Sans option, comportement actuel inchangé.

Affiche un tableau vérifiable (md5, taille, PE, imports complets par DLL,
exports, build id, toolchain GCC, variables d'environnement connues) et
rend 0 seulement si la DLL respecte l'ABI du bindail « qui boote ».

Pourquoi (cause prouvée le 2026-12-12) : une DLL MinGW win32 (thread model
win32, sans libwinpthread) crashe au boot contre la libstdc++-6.dll posix
livrée sur les partages (taille/offsets des std::mutex/filebuf différents).
Le pré-vol ancien (delta PE + export + wgpu>=40) laissait passer ces DLL.
Voir docs/perf/PREFLIGHT-ABI.md.

Profil `gta` (défaut, ou auto-détecté si BLES02219/bin/gta présent) — BLOQUANT :
  - `libwinpthread-1.dll` importée ;
  - `KERNEL32.dll` avec exactement 77 fonctions (réf. c36ba73b), ou 78
    fonctions dont la seule ajoutée est `SetPriorityClass` (variante
    procprio : classe processus ABOVE_NORMAL ; vérifiée par nom) ;
  - aucun de TlsAlloc/TlsSetValue/InitializeConditionVariable/
    WakeConditionVariable/SleepConditionVariable* dans les imports
    (signature GCC 14-win32 ; WakeAllConditionVariable inclus) ;
  - ensemble des DLL importées == celui de dll-gta-ref-c36ba73b.dll
    (12 DLL, mêmes noms à la casse près) : toute DLL en plus/en moins
    refuse ; l'ajout de fonctions dans une DLL déjà présente (ex. wgpu)
    reste toléré (hors fonctions interdites ci-dessus) ;
  - chaînes `GCC: (GNU) 14-posix` présent et `14-win32` absent si présentes
    dans le binaire (sinon avertissement, jamais bloquant à lui seul) ;
  - 6 exports nommés, `ps3base_uwp_main` exporté, build id présent
    (ou `unversioned` explicite) ;
  - delta PE == 0, ou queue = table COFF seule (cf. ci-dessous).

Profil `lego` (--profile lego) — la DLL prouvée a34257f7 est elle-même
win32 (KERNEL32 90, GCC 14-win32) et boote : l'ABI gta est donc affichée
en AVERTISSEMENT, jamais bloquante. Restent bloquants : delta PE, export,
wgpu>=40, 6 exports, build id, ensemble des DLL importées == profil lego.

Delta PE : la référence c36ba73b/precreate-1659 portent une table COFF
(PointerToSymbolTable+NumberOfSymbols, sections /N) après /113 : seule
une queue strictement COFF (rien après la table des chaînes) est admise ;
toute autre queue refuse. Python 3 stdlib uniquement, lecture seule.
Sorties : 0 = OK, 1 = REFUSÉ (ou usage), 2 = illisible (fichier/PE KO).
"""
import hashlib
import mmap
import os
import re
import struct
import sys

ENV_VARS = ("GOWA_SPU_AOT_EPOCH", "PS3BASE_SPU_BRTRACE", "PS3BASE_SPURS_PROBE")
REQUIRED_EXPORT = "ps3base_uwp_main"
MIN_WGPU_FUNCS = 40
EXPECTED_EXPORTS = 6
REF_KERNEL32_COUNT = 77
# Variante procprio : seul import KERNEL32 supplémentaire toléré (vérifié
# par nom, pas par simple comptage) — SetPriorityClass sur le processus.
ALLOWED_EXTRA_KERNEL32 = frozenset({"SetPriorityClass"})

# Signature GCC 14-win32 (thread model win32) : interdite en profil gta.
FORBIDDEN_IMPORTS = frozenset({
    "TlsAlloc", "TlsSetValue", "TlsFree",
    "InitializeConditionVariable", "WakeConditionVariable",
    "WakeAllConditionVariable",
})
FORBIDDEN_PREFIXES = ("SleepConditionVariable",)

# Ensemble de référence GTA (dll-gta-ref-c36ba73b.dll, 12 DLL, md5
# c36ba73beeb2ce327c031a3249c4a6ff). Noms comparés en minuscules.
REF_GTA_DLLS = frozenset({
    "api-ms-win-core-synch-l1-2-0.dll", "dbghelp.dll", "kernel32.dll",
    "libgcc_s_seh-1.dll", "libstdc++-6.dll", "libwinpthread-1.dll",
    "mfplat.dll", "msvcrt.dll", "ole32.dll", "user32.dll",
    "wgpu_native.dll", "winmm.dll",
})
# Profil LEGO (d'après dll-lego-proven-a34257f7.dll, 11 DLL) : pas de
# libwinpthread, et api-ms-win-core-synch-l1-2-0 exposant les CondVar.
REF_LEGO_DLLS = frozenset({
    "api-ms-win-core-synch-l1-2-0.dll", "dbghelp.dll", "kernel32.dll",
    "libgcc_s_seh-1.dll", "libstdc++-6.dll", "mfplat.dll",
    "msvcrt.dll", "ole32.dll", "user32.dll", "wgpu_native.dll",
    "winmm.dll",
})

GCC_RE = re.compile(rb"GCC: \(GNU\) ([0-9]+(?:\.[0-9]+)?)-(posix|win32)")

# Référence Grove.exe officielle de gta-unif (295 424 o) : tout autre
# md5 = coquille modifiée/non restaurée (docs/perf/GROVE-EXE-PREFLIGHT.md).
GROVE_REF_MD5 = "8014db23349261421a3bf6720441d8f1"
GROVE_REF_SIZE = 295424


def fail(msg):
    print(f"ERREUR: {msg}")
    print("VERDICT: REFUSÉ — entrée illisible")
    sys.exit(2)


def md5_of(path):
    h = hashlib.md5()
    with open(path, "rb") as f:
        while True:
            chunk = f.read(4 << 20)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def rva_to_off(sections, rva):
    for _name, va, vsz, rawsz, rawptr in sections:
        if va <= rva < va + max(vsz, rawsz):
            return rawptr + (rva - va)
    if sections and rva < sections[0][1]:
        return rva
    return None


def cstr(data, off):
    end = data.find(b"\x00", off)
    if end < 0:
        end = len(data)
    return data[off:end].decode("utf-8", "replace")


def count_occurrences(data, needle):
    n, i = 0, 0
    while True:
        j = data.find(needle, i)
        if j < 0:
            return n
        n += 1
        i = j + 1


BUILD_ID_RE = re.compile(rb"[A-Za-z0-9][A-Za-z0-9._+\-]{1,80}")


def _plausible_build_id(cand):
    """Id plausible à l'ancre exacte : chaîne C complète, caractères
    d'id usuels, hors littéraux de repli ('unversioned' n'est pas un id,
    c'est le repli du site d'impression quand ps3base_build_id est nul)."""
    if not cand or cand in (b"unversioned", b"ID UNVERSIONED", b"-dirty"):
        return False
    if not all(32 <= b <= 126 for b in cand):
        return False
    return BUILD_ID_RE.fullmatch(cand) is not None


def extract_build_id(data):
    """Retourne (valeur | None, explicite_unversioned, méthode).

    Structure réelle (observée sur 8 DLL, flux NAS + locales) : le bloc
    de littéraux du site d'impression est
        <ps3base_build_id>\\0unversioned\\0[-dirty\\0|ID UNVERSIONED\\0-dirty\\0]id %s\\0build\\0
    suivi, aligné/loué ailleurs, du littéral décorrélé 'ID UNVERSIONED'.
    ps3base_build_id est la chaîne **directement adjacente** avant
    'unversioned' (lui-même directement adjacent à l'ancre 'id %s').
    L'ancien test b"ID UNVERSIONED" dans data[unv:anchor+40] était faux
    pour les ids longs (>=17 car.) : plus l'id est long, plus l'ancre
    recule et plus la fenêtre arbitraire anchor+40 attrape ce littéral
    décorrélé -> faux « unversioned explicite » (asyncpipe-posix-2043,
    20 car. ; ppuprio-posix-2041, 18 car.). On ne déclare donc
    'unversioned' explicite que si **aucun** id plausible n'est lu à
    l'ancre exacte (chaîne adjacente à 'unversioned').
    """
    i = data.find(b"build: id ")
    if i >= 0:
        tok = data[i + 10:].split(b"\x00")[0].split()[0] if data[i + 10:].split() else b""
        if tok and BUILD_ID_RE.fullmatch(tok):
            return tok.decode(), False, "littéral 'build: id <valeur>'"
    anchor = data.find(b"id %s\x00build\x00")
    if anchor < 0:
        return None, False, "introuvable (ni littéral 'build: id ', ni ancre 'id %s')"
    unv = data.rfind(b"\x00unversioned\x00", 0, anchor)
    if unv < 0:
        return None, False, "introuvable ('unversioned' absent avant l'ancre 'id %s')"
    prev_nul = data.rfind(b"\x00", 0, unv)
    cand = data[prev_nul + 1:unv]
    if _plausible_build_id(cand):
        return cand.decode(), False, "chaîne adjacente à 'unversioned'/'id %s' (ancre exacte)"
    # Aucun id plausible à l'ancre exacte : repli explicite (c36ba73b :
    # '..\\0unversioned\\0-dirty\\0id %s' / LEGO : id\\0unversioned\\0ID UNVERSIONED...).
    return None, True, ("« unversioned » explicite (aucun id plausible adjacent : "
                        f"chaîne adjacente={cand!r})")


def coff_tail_ok(data, size, last_end, ptrsym, nsym):
    """Queue après les sections = table COFF seule ? (PointerToSymbolTable
    + nsym*18 octets + table des chaînes dont le 1er mot = sa taille)."""
    if ptrsym == 0 or nsym == 0:
        return False
    if ptrsym != last_end:
        return False
    stroff = ptrsym + nsym * 18
    if stroff + 4 > size:
        return False
    strlen = struct.unpack_from("<I", data, stroff)[0]
    return stroff + strlen == size and strlen >= 4


HELP = __doc__ + """
Exemple :
    python3 dll-preflight.py artifacts/gta/dll-gta-ref-c36ba73b.dll
    python3 dll-preflight.py --profile lego artifacts/lego/dll-lego-proven-a34257f7.dll

Format de sortie :
    Tableau (fichier, taille, md5, profil, PE et delta, imports par DLL,
    exports nommés, build id, toolchain GCC, variables d'environnement
    connues), puis contrôle et verdict :
        VERDICT: OK — DLL admissible pour une session console   (exit 0)
        VERDICT: REFUSÉ — <raison(s)>                            (exit 1)
"""


def main(argv):
    args = argv[1:]
    profile = None
    grove_md5_expected = GROVE_REF_MD5
    share_path = None
    while args and args[0] in ("--profile", "--grove-md5", "--share"):
        if args[0] == "--profile":
            if len(args) < 2 or args[1] not in ("gta", "lego"):
                print("usage: dll-preflight.py [--profile gta|lego] "
                      "[--grove-md5 <md5>] [--share <chemin>] <dll>")
                return 1
            profile, args = args[1], args[2:]
        elif args[0] == "--grove-md5":
            if len(args) < 2:
                print("usage: dll-preflight.py [--profile gta|lego] "
                      "[--grove-md5 <md5>] [--share <chemin>] <dll>")
                return 1
            grove_md5_expected, args = args[1], args[2:]
        else:  # --share
            if len(args) < 2:
                print("usage: dll-preflight.py [--profile gta|lego] "
                      "[--grove-md5 <md5>] [--share <chemin>] <dll>")
                return 1
            share_path, args = args[1], args[2:]
    if len(args) == 1 and args[0] in ("-h", "--help"):
        print(HELP)
        return 0
    if len(args) != 1:
        print("usage: dll-preflight.py [--profile gta|lego] "
              "[--grove-md5 <md5>] [--share <chemin>] <dll>")
        return 1
    path = args[0]
    if not os.path.isfile(path):
        fail(f"fichier absent : {path}")
    try:
        size = os.path.getsize(path)
        digest = md5_of(path)
    except OSError as e:
        fail(str(e))

    reasons = []   # bloquants
    warnings = []  # non bloquants (profil lego / ABI indicative)
    print("DLL pré-session (dll-preflight.py)")
    print("=================================")
    print(f"fichier : {path}")
    print(f"taille  : {size} octets")
    print(f"md5     : {digest}")

    with open(path, "rb") as f:
        data = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
        if len(data) < 0x40 or data[:2] != b"MZ":
            fail("pas un PE (signature MZ absente)")
        e_lfanew = struct.unpack_from("<I", data, 0x3C)[0]
        if data[e_lfanew:e_lfanew + 4] != b"PE\x00\x00":
            fail("signature PE\\0\\0 absente")
        coff = e_lfanew + 4
        machine, nsec, _td, ptrsym, nsym, optsz, _chars = struct.unpack_from(
            "<HHIIIHH", data, coff)
        opt = coff + 20
        magic = struct.unpack_from("<H", data, opt)[0]
        pe32plus = magic == 0x20B
        dd = opt + (112 if pe32plus else 96)
        exp_rva, _exp_sz = struct.unpack_from("<II", data, dd)
        imp_rva, _imp_sz = struct.unpack_from("<II", data, dd + 8)
        thunk_fmt, thunk_sz = ("<Q", 8) if pe32plus else ("<I", 4)
        ord_flag = (1 << 63) if pe32plus else (1 << 31)

        sections = []
        sect_off = opt + optsz
        for k in range(nsec):
            o = sect_off + k * 40
            name = data[o:o + 8].rstrip(b"\x00").decode("utf-8", "replace")
            vsz, va, rawsz, rawptr = struct.unpack_from("<IIII", data, o + 8)
            sections.append((name, va, vsz, rawsz, rawptr))

        # ---- profil (auto-détection : BLES02219 / bin/gta => gta) --------
        markers = {b"BLES02219": "BLES02219", b"bin/gta": "bin/gta",
                   b"NPUB31708": "NPUB31708", b"bin/lego": "bin/lego"}
        hits = [lbl for needle, lbl in markers.items() if data.find(needle) >= 0]
        if "BLES02219" in hits or "bin/gta" in hits:
            auto = "gta"
        elif "NPUB31708" in hits or "bin/lego" in hits:
            auto = "lego"  # prouvée a34257f7 win32 qui boote : ABI en avertissement
        else:
            auto = None
        if profile is None:
            profile = auto or "gta-abi"  # sans marqueur : ABI gta, notée telle quelle
        blocking_abi = (profile == "gta") or (profile == "gta-abi")
        ref_dlls = REF_LEGO_DLLS if profile == "lego" else REF_GTA_DLLS

        print("\nPE")
        print(f"  machine      : 0x{machine:04x} "
              f"({'AMD64' if machine == 0x8664 else 'autre'})")
        print(f"  sections     : {nsec}")
        for name, _va, _vsz, rawsz, rawptr in sections:
            print(f"    {name:8} offset={rawptr:#x} taille={rawsz:#x} "
                  f"fin={rawptr + rawsz:#x}")
        last_name, last_end = max(
            ((nm, rp + rs) for nm, _va, _vz, rs, rp in sections if rs > 0),
            key=lambda t: t[1])
        delta = size - last_end
        coff_tail = delta > 0 and coff_tail_ok(data, size, last_end, ptrsym, nsym)
        delta_ok = delta == 0 or coff_tail
        print(f"  dernier offset+taille : {last_end} ({last_name})"
              f" ; taille fichier {size} ; delta = {delta}"
              f" ; table COFF PointerToSymbolTable={ptrsym} NumberOfSymbols={nsym}"
              f" -> queue {'COFF seule (admise)' if coff_tail else 'autre'}")
        if not delta_ok:
            reasons.append(f"delta PE = {delta} (attendu 0, ou queue COFF seule)")

        # ---- imports -------------------------------------------------------
        imports = {}   # nom DLL (cas d'origine) -> liste de fonctions
        if imp_rva:
            ioff = rva_to_off(sections, imp_rva)
            idx = 0
            while ioff is not None:
                oft, _ts, _fwd, name_rva, ft = struct.unpack_from(
                    "<IIIII", data, ioff + idx * 20)
                if oft == 0 and name_rva == 0 and ft == 0:
                    break
                nm_off = rva_to_off(sections, name_rva)
                dll_name = cstr(data, nm_off) if nm_off is not None else "?"
                thunk_rva = oft or ft
                toff = rva_to_off(sections, thunk_rva)
                funcs = []
                if toff is not None:
                    while True:
                        val = struct.unpack_from(thunk_fmt, data, toff + len(funcs) * thunk_sz)[0]
                        if val == 0:
                            break
                        if val & ord_flag:
                            funcs.append(f"ord{val & 0xFFFF}")
                        else:
                            # Entrée hint/name : hint uint16 puis nom C.
                            foff = rva_to_off(sections, val & 0x7FFFFFFF)
                            funcs.append(cstr(data, foff + 2) if foff is not None else "?")
                imports[dll_name] = funcs
                idx += 1

        counts = {k.lower(): len(v) for k, v in imports.items()}
        all_funcs = [fn for fs in imports.values() for fn in fs]
        forbidden = sorted({fn for fn in all_funcs
                            if fn in FORBIDDEN_IMPORTS
                            or fn.startswith(FORBIDDEN_PREFIXES)})

        print("\nImports (DLL : nombre de fonctions)")
        for dll_name in sorted(imports, key=str.lower):
            mark = ""
            if dll_name.lower() == "wgpu_native.dll":
                mark = f"  <-- requis (>={MIN_WGPU_FUNCS})"
            print(f"  {dll_name:32} {len(imports[dll_name])}{mark}")

        # ABI threading MinGW (profil gta bloquant, lego : avertissement)
        abi_msgs = []
        if "libwinpthread-1.dll" not in counts:
            abi_msgs.append("libwinpthread-1.dll absent des imports "
                            "(thread model MinGW win32, signature GCC 14-win32)")
        k32 = counts.get("kernel32.dll", 0)
        k32_funcs = next((v for kk, v in imports.items()
                          if kk.lower() == "kernel32.dll"), [])
        has_spc = "SetPriorityClass" in k32_funcs
        # Tolérance ciblée procprio : 78 admis seulement si l'import
        # supplémentaire est SetPriorityClass (vérifié par nom).
        k32_ok = (k32 == REF_KERNEL32_COUNT
                  or (k32 == REF_KERNEL32_COUNT + 1
                      and has_spc
                      and sum(1 for f in k32_funcs
                              if f == "SetPriorityClass") == 1))
        if not k32_ok:
            abi_msgs.append(f"KERNEL32.dll : {k32} fonctions "
                            f"(77 attendues, référence c36ba73b/vtxcache2-1839 posix"
                            f" ; 78 admis seulement avec SetPriorityClass"
                            f" (procprio), SetPriorityClass présent : {has_spc})")
        if forbidden:
            abi_msgs.append("imports interdits (signature GCC 14-win32) présents : "
                            + ", ".join(forbidden))
        for msg in abi_msgs:
            (reasons if blocking_abi else warnings).append(msg)
        print("  ABI threading : " + ("; ".join(abi_msgs) if abi_msgs else "OK"))

        # Ensemble des DLL importées (tolérance : fonctions ajoutées
        # dans une DLL déjà présente, ex. wgpu ; jamais de DLL en plus/moins)
        got = set(counts)
        extra, missing = sorted(got - ref_dlls), sorted(ref_dlls - got)
        dll_set_ok = not extra and not missing
        if extra:
            reasons.append("DLL importée(s) en plus vs référence : " + ", ".join(extra))
        if missing:
            reasons.append("DLL importée(s) manquante(s) vs référence : " + ", ".join(missing))
        print(f"  Ensemble DLL ({len(got)} importées, {len(ref_dlls)} en référence "
              f"'{profile}') : {'OK' if dll_set_ok else 'ÉCHEC'}")

        wgpu = counts.get("wgpu_native.dll", 0)
        wgpu_ok = wgpu >= MIN_WGPU_FUNCS
        if "wgpu_native.dll" not in counts:
            reasons.append("wgpu_native.dll absent des imports (backend WebGPU réel requis)")
        elif not wgpu_ok:
            reasons.append(f"wgpu_native.dll : {wgpu} fonctions (< {MIN_WGPU_FUNCS})")

        # ---- exports -------------------------------------------------------
        exports = []
        nfunc = 0
        if exp_rva:
            eoff = rva_to_off(sections, exp_rva)
            _base, nfunc, nnames, _af, addr_names, _ao = struct.unpack_from(
                "<IIIIII", data, eoff + 16)
            noff = rva_to_off(sections, addr_names)
            for k in range(nnames):
                nrva = struct.unpack_from("<I", data, noff + k * 4)[0]
                noff2 = rva_to_off(sections, nrva)
                exports.append(cstr(data, noff2) if noff2 is not None else "?")
        print(f"\nExports ({len(exports)} nommés / {nfunc} fonctions)")
        for name in exports:
            mark = "  <-- requis" if name == REQUIRED_EXPORT else ""
            print(f"  {name}{mark}")
        export_ok = REQUIRED_EXPORT in exports
        if not export_ok:
            reasons.append(f"{REQUIRED_EXPORT} absent des exports")
        exports_ok = len(exports) == EXPECTED_EXPORTS and nfunc == EXPECTED_EXPORTS
        if not exports_ok:
            reasons.append(f"exports : {len(exports)} nommés / {nfunc} fonctions "
                           f"(6 attendus)")

        # ---- build id + toolchain + variables d'environnement -------------
        build_id, unversioned, method = extract_build_id(data)
        build_ok = build_id is not None or unversioned
        if not build_ok:
            reasons.append("build id absent (ni valeur adjacente à 'unversioned', "
                           "ni 'unversioned' explicite)")
        print("\nBuild id")
        print(f"  valeur : {build_id if build_id else ('unversioned (explicite)' if unversioned else '—')}  (méthode : {method})")
        print(f"  littéral 'build: id ' présent : "
              f"{'oui' if data.find(b'build: id ') >= 0 else 'non (construit : build + id %s)'}")

        gcc_tags = sorted({f"{v.decode()}-{m.decode()}" for v, m in GCC_RE.findall(data)})
        has_posix14 = any(t.startswith("14-posix") for t in gcc_tags)
        has_win32 = any(t.endswith("-win32") for t in gcc_tags)
        print("\nToolchain GCC (.comment / chaînes)")
        print(f"  étiquettes : {', '.join(gcc_tags) if gcc_tags else 'aucune'}")
        if gcc_tags:
            if blocking_abi and has_win32:
                # '13-win32' seul = artefacts .o du builder, toléré ;
                # '14-win32' = signature du build courant : bloquant.
                bad = [t for t in gcc_tags if t.startswith("14-win32")]
                if bad:
                    reasons.append("toolchain win32 détectée : " + ", ".join(bad)
                                   + " (GCC 14-posix requis)")
                elif has_posix14:
                    print("  note : '*-win32' anciens présents (artefacts), "
                          "'14-posix' présent — toléré")
                else:
                    reasons.append("aucune étiquette '14-posix' (étiquettes : "
                                   + ", ".join(gcc_tags) + ")")
            elif not has_posix14:
                warnings.append("aucune chaîne 'GCC 14-posix' "
                                f"(étiquettes : {', '.join(gcc_tags)})")
            elif has_win32 and not blocking_abi:
                warnings.append("chaînes win32 présentes (profil lego : non bloquant)")
        else:
            warnings.append("aucune chaîne GCC:*-(posix|win32) lisible "
                            "(contrôle ABI par imports/KERNEL32 seul)")

        print("\nVariables d'environnement connues (présence dans le binaire)")
        for var in ENV_VARS:
            n = count_occurrences(data, var.encode())
            print(f"  {var:24} : {'absente' if n == 0 else f'présente ({n} occ.)'}")

    # ---- Grove.exe du partage (--share, gta-unif uniquement) ---------------
    # Sans --share : aucun contrôle (comportement actuel inchangé). Avec :
    # relit <share>/Grove.exe en flux (4 Mo à la fois, jamais de copie) et
    # refuse si md5/taille diffèrent de l'attendu (défaut 8014db23…/295424 o).
    # En test : <share> local, sinon le fichier Grove.exe du partage.
    if share_path:
        _grove_path = os.path.join(share_path, "Grove.exe")
        print(f"\nGrove.exe (partage {share_path})")
        if not os.path.isfile(_grove_path):
            reasons.append(f"Grove.exe absent du partage: {_grove_path}")
            print(f"  {_grove_path} ABSENT — Grove.exe modifié/non restauré — partage dirty")
        else:
            try:
                _grove_md5 = md5_of(_grove_path)
                _grove_size = os.path.getsize(_grove_path)
            except OSError as _e:
                reasons.append(f"Grove.exe illisible: {_e}")
                print(f"  illisible ({_e}) — Grove.exe modifié/non restauré — partage dirty")
            else:
                _grove_ok = (_grove_md5 == grove_md5_expected)
                print(f"  md5 lu     : {_grove_md5}")
                print(f"  md5 attendu: {grove_md5_expected} (défaut {GROVE_REF_MD5})")
                print(f"  taille     : {_grove_size} octets (référence {GROVE_REF_SIZE})")
                if not _grove_ok:
                    reasons.append(
                        f"Grove.exe modifié/non restauré — partage dirty "
                        f"(md5={_grove_md5} != attendu {grove_md5_expected})")
                    print("  Grove.exe modifié/non restauré — partage dirty")
                elif _grove_size != GROVE_REF_SIZE:
                    reasons.append(
                        f"Grove.exe modifié/non restauré — partage dirty "
                        f"(taille={_grove_size} != {GROVE_REF_SIZE})")
                    print("  Grove.exe modifié/non restauré — partage dirty (taille)")
                else:
                    print("  Grove.exe : md5 conforme (relu en flux)")

    print("\nContrôle")
    print(f"  profil                   : {profile}"
          f"{' (marqueurs: ' + ', '.join(hits) + ')' if hits else ' (sans marqueur)'}"
          f" — ABI {'BLOQUANTE' if blocking_abi else 'avertissement'}")
    print(f"  delta PE == 0/COFF seule : {'OK' if delta_ok else 'ÉCHEC'}")
    print(f"  {REQUIRED_EXPORT} exporté    : {'OK' if export_ok else 'ÉCHEC'}")
    print(f"  exports == 6             : {'OK' if exports_ok else 'ÉCHEC'}")
    print(f"  build id présent         : {'OK' if build_ok else 'ÉCHEC'}")
    print(f"  wgpu_native.dll >= {MIN_WGPU_FUNCS} fonctions      : "
          f"{'OK' if wgpu_ok else 'ÉCHEC'} ({wgpu})")
    abi_ok = not abi_msgs
    print(f"  ABI posix (libwinpthread/KERNEL32=77|78+SetPriorityClass/sans TLS-CondVar) : "
          f"{'OK' if abi_ok else 'ÉCHEC'}")
    print(f"  ensemble DLL == référence : {'OK' if dll_set_ok else 'ÉCHEC'}")
    for w in warnings:
        print(f"  AVERTISSEMENT : {w}")

    if reasons:
        print(f"\nVERDICT: REFUSÉ — {'; '.join(reasons)}")
        return 1
    print("\nVERDICT: OK — DLL admissible pour une session console")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
