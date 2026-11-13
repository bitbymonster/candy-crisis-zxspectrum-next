#!/usr/bin/env python3
"""The build's version, X.Y.Z, from git (CLAUDE.md, "Versions"): on a branch release_X_Y, X and
Y from its name and Z the commits since the tag vX.Y.0 it began at (tools/make_release.sh); on
main (or any other branch) 0.0 and the commits since the first.  0.0.0 without git.  Printed
for meson's vcs_tag (src/version.h.in).  With --dev: 1 for a 0.0 build (a development one), 0
for a release's (as rainbowislands' RI_DEV: not used here yet)."""
import os
import re
import subprocess
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")


def git(*args):
    return subprocess.run(["git", *args], cwd=ROOT, capture_output=True, text=True, check=True).stdout.strip()


try:
    m = re.fullmatch(r"release_(\d+)_(\d+)", git("rev-parse", "--abbrev-ref", "HEAD"))
    if "--dev" in sys.argv:  # (from the branch alone: a release's never counts as one)
        print(0 if m else 1)
    else:
        if m:
            x, y = m.groups()
            z = git("rev-list", "--count", f"v{x}.{y}.0..HEAD")
        else:
            x = y = "0"
            z = git("rev-list", "--count", "HEAD")
        print(f"{x}.{y}.{z}")
except (OSError, subprocess.CalledProcessError):
    print(1 if "--dev" in sys.argv else "0.0.0")
