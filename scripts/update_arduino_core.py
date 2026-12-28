#!/usr/bin/env python3
"""Replace system/ and variants/ by those of a version of the Arduino core for the STM32.

Usage: python3 scripts/update_arduino_core.py 3.1.0

Run it in a branch without uncommitted changes. The result is staged, not committed.
The files of KEPT are ours, the others are an exact copy: never edit them here, or the next update
loses the change. The script stops when it finds such a change.
"""

import subprocess
import sys
from pathlib import Path

CORE = "https://github.com/stm32duino/Arduino_Core_STM32.git"
VERSION = "system/ARDUINO_CORE_VERSION"
WB55 = "variants/STM32WBxx/WB55R(C-E-G)V"
KEPT = [
    VERSION,
    "system/CMSIS_5",
    f"{WB55}/PeripheralPins_P_NUCLEO_WB55RG.c",
    f"{WB55}/PeripheralPins_STEAM32_WB55RG.c",
    f"{WB55}/variant_STEAM32_WB55RG.cpp",
    f"{WB55}/variant_STEAM32_WB55RG.h",
]


def git(*args, stdin=None):
    return subprocess.run(
        ["git", *args], check=True, stdout=subprocess.PIPE, text=True, input=stdin
    ).stdout


def is_kept(path):
    return any(path == kept or path.startswith(kept + "/") for kept in KEPT)


def files(commit):
    """The lines of `git ls-tree` for system/ and variants/, by path."""
    lines = git("ls-tree", "-r", "-z", commit, "system", "variants").split("\0")
    return {line.split("\t", 1)[1]: line for line in lines if line}


def fetch(*refs):
    """The commits of these references of the core. One fetch for all: a second one can fail."""
    git("fetch", "--quiet", "--no-tags", "--depth", "1", CORE, *refs)
    head = Path(git("rev-parse", "--git-path", "FETCH_HEAD").strip()).read_text(encoding="utf-8")
    return [line.split()[0] for line in head.splitlines()]


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    if git("status", "--porcelain"):
        sys.exit("There are uncommitted changes.")

    ours = files("HEAD")
    copied = {path: line for path, line in ours.items() if not is_kept(path)}
    previous = git("show", f"HEAD:{VERSION}").split()[1]
    before, commit = fetch(previous, f"refs/tags/{sys.argv[1]}")
    original = {path: line for path, line in files(before).items() if not is_kept(path)}
    changed = sorted(p for p in copied.keys() | original.keys() if copied.get(p) != original.get(p))
    if changed:
        sys.exit("These files are not those of the core:\n" + "\n".join(changed))

    core = files(commit)
    new = {path: line for path, line in core.items() if not is_kept(path)}
    git("rm", "-r", "--quiet", "--cached", "system", "variants")
    kept = [line for path, line in ours.items() if is_kept(path)]
    git("update-index", "-z", "--index-info", stdin="\0".join([*kept, *new.values()]) + "\0")

    # The index is ready: bring the working tree to it.
    tree = git("write-tree").strip()
    git("read-tree", "HEAD")
    git("update-index", "-q", "--refresh")
    git("read-tree", "-m", "-u", "HEAD", tree)
    Path(git("rev-parse", "--show-toplevel").strip(), VERSION).write_text(
        f"{sys.argv[1]} {commit}\n", encoding="utf-8"
    )
    git("add", "--", f":/{VERSION}")
    print(git("diff", "--cached", "--shortstat").strip())
    for path in sorted(set(core) & set(ours)):
        if is_kept(path):
            print("Ours, to compare with the one of the core:", path)


if __name__ == "__main__":
    main()
