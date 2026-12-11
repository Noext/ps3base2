#!/usr/bin/env python3
"""build_id.py -- the identity generator names the commits a build came from.

Light and public: it builds two throwaway git repositories, never reads a game.
It pins the tool's contract because the string ends up in a log and on screen,
where a wrong commit is worse than no commit.
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TOOL = ROOT / "tools" / "gen_build_id.py"
DATE = "2026-12-11"


def git(repo, *args):
    return subprocess.run(
        ["git", "-C", str(repo), *args],
        check=True,
        capture_output=True,
        text=True,
    )


def make_repo(path):
    path.mkdir()
    git(path, "init", "-q")
    git(path, "config", "user.email", "build-id@test.invalid")
    git(path, "config", "user.name", "build id test")
    git(path, "config", "commit.gpgsign", "false")
    (path / "file").write_text("one\n")
    git(path, "add", "file")
    git(path, "commit", "-q", "-m", "one")
    return git(path, "rev-parse", "--short=8", "HEAD").stdout.strip()


def run(runtime, port=None):
    cmd = [sys.executable, str(TOOL), "--runtime-repo", str(runtime), "--date", DATE]
    if port is not None:
        cmd += ["--port-repo", str(port)]
    result = subprocess.run(cmd, check=True, capture_output=True, text=True)
    return result.stdout.strip()


def main():
    failures = []

    def check(name, got, want):
        if got != want:
            failures.append(f"{name}: got {got!r}, want {want!r}")

    tmp = Path(tempfile.mkdtemp(prefix="ps3base-build-id-"))
    try:
        runtime = tmp / "runtime"
        port = tmp / "port"
        runtime_commit = make_repo(runtime)
        port_commit = make_repo(port)

        check("clean runtime", run(runtime), f"{runtime_commit}-{DATE}")
        check(
            "runtime and port",
            run(runtime, port),
            f"{runtime_commit}+{port_commit}-{DATE}",
        )

        with (runtime / "file").open("a") as f:
            f.write("two\n")
        check(
            "runtime dirty",
            run(runtime, port),
            f"{runtime_commit}-dirty+{port_commit}-{DATE}",
        )

        git(runtime, "checkout", "--", "file")
        with (port / "file").open("a") as f:
            f.write("three\n")
        check(
            "port dirty",
            run(runtime, port),
            f"{runtime_commit}+{port_commit}-dirty-{DATE}",
        )

        # Both trees dirty at once: the runtime's flag sits between the two
        # commits, and the port token must survive it.
        with (runtime / "file").open("a") as f:
            f.write("two\n")
        check(
            "runtime and port dirty",
            run(runtime, port),
            f"{runtime_commit}-dirty+{port_commit}-dirty-{DATE}",
        )

        # An untracked file is not a source modification.
        git(runtime, "checkout", "--", "file")
        git(port, "checkout", "--", "file")
        (port / "untracked").write_text("scratch\n")
        check(
            "untracked is not dirty",
            run(runtime, port),
            f"{runtime_commit}+{port_commit}-{DATE}",
        )
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    if failures:
        for failure in failures:
            print(f"FAIL {failure}")
        return 1
    print("build_id: 6 checks pass")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
