#!/usr/bin/env python3
"""gen_build_id.py -- say WHICH runtime and port a binary was built from.

The runtime compiles PS3BASE_BUILD_ID into the binary (runtime/include/runtime/
build_id.h); the packaging build feeds this tool's output to the compiler:

    cmake -DPS3BASE_BUILD_ID="$(tools/gen_build_id.py \\
        --port-repo /path/to/port)" ...

The format is:

    <runtime>[-dirty][+<port>[-dirty]]-<YYYY-MM-DD>

`<runtime>` and `<port>` are 8-character git revisions. The date is UTC so two
machines packaging the same checkout agree. The port repository is optional: a
runtime built on its own has one commit, and a title port adds its own.

This tool reads git metadata only. It never reads game files, firmware or keys,
and it writes nothing unless asked.

Usage:
    tools/gen_build_id.py [--runtime-repo DIR] [--port-repo DIR]
                          [--date YYYY-MM-DD]

Prints: 78853439+1a2b3c4d-dirty-2026-12-11
Exit: 0 on success, 2 when a requested repository cannot be identified.
"""
import argparse
import datetime
import re
import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent


def git(repo, *args):
    return subprocess.run(
        ["git", "-C", str(repo), *args],
        check=False,
        capture_output=True,
        text=True,
    )


def revision(repo):
    """The 8-character HEAD revision of `repo`, or exit 2 with git's reason."""
    result = git(repo, "rev-parse", "--short=8", "HEAD")
    if result.returncode != 0:
        reason = (result.stderr or result.stdout).strip() or "not a git checkout"
        sys.exit(f"gen_build_id: {repo}: {reason}")
    value = result.stdout.strip()
    if not value:
        sys.exit(f"gen_build_id: {repo}: git returned no revision")
    return value


def dirty(repo):
    """True when a tracked file in `repo` differs from HEAD.

    Untracked files do not count: a build directory beside the checkout is not a
    modification of the build's source. The identity is about the sources.
    """
    result = git(repo, "status", "--porcelain", "--untracked-files=no")
    if result.returncode != 0:
        reason = (result.stderr or result.stdout).strip() or "git status failed"
        sys.exit(f"gen_build_id: {repo}: {reason}")
    return bool(result.stdout.strip())


def identity(runtime_repo, port_repo, date):
    runtime = revision(runtime_repo)
    text = runtime
    if dirty(runtime_repo):
        text += "-dirty"

    if port_repo is not None and port_repo.resolve() != runtime_repo.resolve():
        port = revision(port_repo)
        text += "+" + port
        if dirty(port_repo):
            text += "-dirty"

    return text + "-" + date


def main(argv=None):
    parser = argparse.ArgumentParser(
        description="Print the build identity compiled into the runtime."
    )
    parser.add_argument(
        "--runtime-repo",
        type=Path,
        default=REPO_ROOT,
        help="runtime checkout (default: the tree containing this tool)",
    )
    parser.add_argument(
        "--port-repo",
        type=Path,
        default=None,
        help="optional title-port checkout; adds its commit to the identity",
    )
    parser.add_argument(
        "--date",
        default=datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%d"),
        help="build date, YYYY-MM-DD (default: today, UTC)",
    )
    args = parser.parse_args(argv)

    if not re.fullmatch(r"\d{4}-\d{2}-\d{2}", args.date):
        parser.error("--date must be YYYY-MM-DD")

    print(identity(args.runtime_repo, args.port_repo, args.date))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
