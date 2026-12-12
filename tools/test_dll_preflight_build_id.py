#!/usr/bin/env python3
"""Tests de extract_build_id() (dll-preflight.py) — faux « unversioned ».

Structure réelle observée en flux sur le NAS (_candidates/gta/) et en
local (artifacts/) : ps3base_build_id est la chaîne directement
adjacente avant 'unversioned', lui-même directement adjacent à l'ancre
'id %s\\0build\\0' ; le littéral 'ID UNVERSIONED' est décorrélé (aligné
ailleurs). L'ancien test cherchait ce littéral dans une fenêtre
arbitraire anchor+40 : pour un id >=17 car. (asyncpipe-posix-2043,
ppuprio-posix-2041, frames-timeline-2050...) la fenêtre l'attrapait ->
faux « unversioned explicite ».

Lancement : python3 tools/test_dll_preflight_build_id.py
(stdlib uniquement ; compatible pytest si présent.)
"""
import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SPEC = importlib.util.spec_from_file_location(
    "dll_preflight", os.path.join(HERE, "dll-preflight.py"))
MOD = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MOD)
extract = MOD.extract_build_id


def blob(build_id, id_unversioned_after_anchor=True):
    """Bloc de littéraux fidèle aux DLL réelles (padding compris)."""
    if build_id is None:
        mid = b"unversioned\x00-dirty\x00"
    else:
        mid = build_id + b"\x00unversioned\x00-dirty\x00"
    after = b"\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00ID UNVERSIONED\x00" \
        if id_unversioned_after_anchor else b"\x00"
    return (b'{"v":1,"t":"present","ts_ns":%llu,"n":%llu}\n'
            b"\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00" + mid
            + b"id %s\x00build\x00" + after + b"PS3BASE_CENSUS\x00")


def check(name, data, want_id):
    got, unv, _method = extract(data)
    if want_id is None:
        ok = got is None and unv is True
    elif want_id is False:
        ok = got is None and unv is False
    else:
        ok = got == want_id and unv is False
    print(f"{'PASS' if ok else 'FAIL'}  {name} -> ({got!r}, unversioned={unv})"
          f"  [attendu {want_id!r}]")
    return ok


def test_long_ids():
    # >=17 car. : l'ancien code lisait « unversioned explicite » (fenêtre).
    assert check("asyncpipe-posix-2043 (20)",
                 blob(b"asyncpipe-posix-2043"), "asyncpipe-posix-2043")
    assert check("ppuprio-posix-2041 (18)",
                 blob(b"ppuprio-posix-2041"), "ppuprio-posix-2041")
    assert check("frames-timeline-2050 (20)",
                 blob(b"frames-timeline-2050"), "frames-timeline-2050")
    assert check("pollless-probe-2009 (18)",
                 blob(b"pollless-probe-2009"), "pollless-probe-2009")


def test_short_and_16_ids():
    assert check("witness-1950", blob(b"witness-1950"), "witness-1950")
    assert check("async-20261212 (16)", blob(b"async-20261212"), "async-20261212")
    assert check("ppuprio-20261212 (16)", blob(b"ppuprio-20261212"), "ppuprio-20261212")


def test_real_unversioned():
    # Référence c36ba73b : aucune valeur adjacente, ID UNVERSIONED présent.
    assert check("unversioned réel (c36ba73b)",
                 blob(None), None)
    # Variante LEGO : 'ID UNVERSIONED' entre 'unversioned' et l'ancre,
    # aucune chaîne d'id adjacente avant 'unversioned'.
    data = (b"\x00\x00\x00\n\x00\x00\x00\x00\x00\x00\x00\x00unversioned\x00"
            b"ID UNVERSIONED\x00-dirty\x00id %s\x00build\x00")
    assert check("unversioned réel (variante LEGO)", data, None)


def test_edge_cases():
    assert check("littéral 'build: id X'", b"build: id foo-1234\x00", "foo-1234")
    assert check("aucune ancre", b"rien a voir \x00", False)
    # Id long + 'ID UNVERSIONED' juste après l'ancre (géométrie exacte
    # de l'ancien faux positif fenêtre anchor+40).
    data = blob(b"asyncpipe-posix-2043")
    assert b"ID UNVERSIONED" in data[data.find(b"id %s\x00build\x00"):]
    assert check("piège fenêtre anchor+40", data, "asyncpipe-posix-2043")


if __name__ == "__main__":
    oks = []
    for fn in (test_long_ids, test_short_and_16_ids, test_real_unversioned, test_edge_cases):
        try:
            fn()
            oks.append(True)
        except AssertionError:
            oks.append(False)
    print("RÉSULTAT:", "OK" if all(oks) else "ÉCHEC")
    sys.exit(0 if all(oks) else 1)
