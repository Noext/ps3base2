#!/usr/bin/env python3
"""No game condition in the common runtime.

Rule: a profile carries IDENTITY only -- which image to boot and under which
title id. The common code (runtime/src, everything outside runtime/src/game/)
therefore never names a game, never compares a profile name to a literal, never
boots an image by a hard-coded name, and is never split into PS3BASE_PROFILE_*
variants. A title that needs a fix needs a fix the runtime owes EVERY title.

Comments are stripped before analysis, deliberately: they cite titles for
provenance ("measured on GTA", "LEGO reaches an HDR surface") and that is
legitimate. What remains is code.

What is reported:
  * any PS3BASE_PROFILE_<GAME> macro;
  * a title id (the ones in docs/ today);
  * profile.name() == "<game>", == "<game>", a bare game identifier;
  * find_image("<game>");
  * a string literal containing a game name, including the spaced form
    ("A S C E N S I O N") the launcher used to carry.

The runtime's environment namespace is GOWA_*: the \\b lets GOWA_LOG through (it
is not a game name), while "gowa.log" and L"GOWA" are leaks and are reported.

An exception that is genuinely right is added to JUSTIFIED as
(relative path, exact fragment of the line) -> reason. Never a whole file.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC = ROOT / "runtime" / "src"

TITLE_IDS = [
    "BLES02219",    # GTA San Andreas
    "NPUB31708",    # LEGO Marvel's Avengers
    "BLES00680",    # Red Dead Redemption
    "NPUB30892",    # SSX
    "BLES01976",    # Minecraft
    "BCES01741",    # Ratchet & Clank 2
    "NPUA80644",    # Ratchet & Clank 2 (HG)
]

GAME = (r"\b(?:gta|gowa|lego|rc2|ssx|rdr|minecraft|red\s+dead|god\s+of\s+war"
        r"|san\s+andreas|ascension)\b")
GAME_FLAT = r"\b(?:gta|gowa|lego|rc2|ssx|rdr|minecraft|ascension)\b"
IMAGE = r"\b(?:gta|gowa|lego|rc2|ssx|rdr|mc|minecraft)\b"

RULES = [
    ("profile macro", re.compile(r"\bPS3BASE_PROFILE_[A-Z0-9_]+\b")),
    ("title id", re.compile(r"\b(?:%s)\b" % "|".join(TITLE_IDS), re.I)),
    ("profile name comparison",
     re.compile(r"\.name\(\)\s*==\s*\"(?:%s)\"" % GAME, re.I)),
    ("game name comparison", re.compile(r"==\s*\"(?:%s)\"" % GAME, re.I)),
    ("hard-coded image",
     re.compile(r"find_image\s*\(\s*\"(?:%s)\"" % IMAGE, re.I)),
    ("game name literal",
     re.compile(r"\"[^\"\n]*(?:%s)[^\"\n]*\"" % GAME, re.I)),
]
BARE = re.compile(r"\b(?:gta|gowa|lego|rc2|ssx|rdr|minecraft)\b", re.I)
LITERAL = re.compile(r'"[^"\n]*"')
FLAT = re.compile(r"\"[^\"\n]*(?:%s)[^\"\n]*\"" % GAME_FLAT, re.I)

JUSTIFIED = {}


def strip_comments(text):
    """Remove comments, keep line numbers."""
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if c == "/" and i + 1 < n and text[i + 1] == "/":
            while i < n and text[i] != "\n":
                out.append(" ")
                i += 1
        elif c == "/" and i + 1 < n and text[i + 1] == "*":
            out.append("  ")
            i += 2
            while i < n and not (text[i] == "*" and i + 1 < n and text[i + 1] == "/"):
                out.append("\n" if text[i] == "\n" else " ")
                i += 1
            if i < n:
                out.append("  ")
                i += 2
        elif c in "\"'":
            quote = c
            out.append(c)
            i += 1
            while i < n:
                out.append(text[i])
                if text[i] == "\\" and i + 1 < n:
                    out.append(text[i + 1])
                    i += 2
                    continue
                if text[i] == "\n":
                    i += 1
                    break
                if text[i] == quote:
                    i += 1
                    break
                i += 1
        else:
            out.append(c)
            i += 1
    return "".join(out)


def rules_for(line):
    hits = [label for label, rx in RULES if rx.search(line)]
    bare = re.sub(r'"[^"\n]*"', '""', line)
    if BARE.search(bare):
        hits.append("bare game identifier")
    for lit in LITERAL.findall(line):
        flat = re.sub(r"[\s_-]", "", lit)
        if FLAT.search('"' + flat + '"') and "game name literal" not in hits:
            hits.append("spaced game name literal")
    return hits


def main():
    root = pathlib.Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else SRC
    if not root.is_dir():
        print("FAIL: %s does not exist" % root)
        return 2

    total = justified = files = 0
    for path in sorted(root.rglob("*")):
        if path.suffix not in (".cpp", ".h"):
            continue
        inside = path.relative_to(root).as_posix()
        if inside.startswith("game/"):
            # Identity lives here, but identity is the ONLY thing it may carry.
            # A second point of extension is how per-game behaviour comes back.
            files += 1
            text = strip_comments(path.read_text(errors="replace"))
            for label in ("self_path", "address_hooks", "install_spu_natives",
                          "install_ppu_shims"):
                for n, line in enumerate(text.splitlines(), 1):
                    if label in line:
                        total += 1
                        print("%s:%d: profile behaviour override '%s'"
                              % (path.relative_to(ROOT).as_posix(), n, label))
            continue
        files += 1
        try:
            raw = path.read_text(errors="replace")
        except OSError as e:
            print("FAIL: %s unreadable: %s" % (path, e))
            return 2
        try:
            shown = path.relative_to(ROOT).as_posix()
        except ValueError:
            shown = str(path)
        orig = raw.splitlines()
        for lineno, line in enumerate(strip_comments(raw).splitlines(), 1):
            hits = rules_for(line)
            if not hits:
                continue
            source = orig[lineno - 1].strip()
            reason = next((r for (f, needle), r in JUSTIFIED.items()
                           if f == inside and needle in source), None)
            if reason:
                justified += 1
                print("justified: %s:%d  %s -- %s"
                      % (shown, lineno, ", ".join(hits), reason))
                continue
            total += 1
            print("%s:%d: %s\n    %s" % (shown, lineno, ", ".join(hits), source[:160]))

    if total:
        print("FAIL: %d game condition(s) in runtime/src outside runtime/src/game/"
              " (%d files scanned, %d justified)" % (total, files, justified))
        return 1
    print("clean: no title identity in %d files of runtime/src outside game/"
          " (%d justified)" % (files, justified))
    return 0


if __name__ == "__main__":
    sys.exit(main())
