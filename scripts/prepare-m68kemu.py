#!/usr/bin/env python3
"""Add the chipset provider to m68kemu: in a private copy, or in your AROS tree with --into."""
import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tarfile

ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT / ".work/native/m68kemu"
PATCH = ROOT / "integration/m68kemu/0001-explicit-chipset-provider.patch"
MODULE = "rom/m68kemu"
# New files the patched module compiles, and their names inside it.
FILES = {
    "integration/m68kemu/m68kemu_provider.c": "m68kemu_provider.c",
    "integration/m68kemu/m68kemu_provider.h": "m68kemu_provider.h",
    "native/client.c": "m68kemu_chipset_client.c",
    "native/chipset_native.h": "chipset_native.h",
    "include/chipset.h": "chipset.h",
    "include/chipset_provider.h": "chipset_provider.h",
    ".work/rigel/include/rigel/rigel_events.h": "rigel/rigel_events.h",
    ".work/rigel/include/rigel/rigel_types.h": "rigel/rigel_types.h",
}


def git(source, *args):
    return subprocess.check_output(["git", "-C", str(source), *args], text=True).strip()


def pinned_revision():
    revision = (ROOT / "deps/aros.rev").read_text().strip()
    recorded = re.search(r"^AROS-Revision: ([0-9a-f]{40})$", PATCH.read_text(encoding="latin1"), re.M)
    if recorded is None or recorded[1] != revision:
        raise RuntimeError(f"{PATCH.name} and deps/aros.rev name different AROS revisions")
    return revision


def archive(source, revision, directory, prefix, destination):
    process = subprocess.Popen(["git", "-C", str(source), "archive", revision,
                                f"--prefix={prefix}", directory], stdout=subprocess.PIPE)
    try:
        with tarfile.open(fileobj=process.stdout, mode="r|") as stream:
            stream.extractall(destination, filter="data")
    finally:
        process.stdout.close()
        if process.wait() != 0:
            raise RuntimeError("Could not export pinned module sources")


def integrate(tree):
    command = ["patch", "--batch", "--forward", "--no-backup-if-mismatch", "-p1", "-i", str(PATCH)]
    # Check every hunk first, so that a mismatch leaves the tree untouched.
    check = subprocess.run([*command, "--dry-run"], cwd=tree, capture_output=True, text=True)
    if check.returncode != 0:
        raise RuntimeError(f"The patch does not apply to {tree}; nothing was changed:\n{check.stdout}")
    subprocess.run(command, cwd=tree, check=True)
    for source, name in FILES.items():
        target = tree / MODULE / name
        target.parent.mkdir(exist_ok=True)
        shutil.copy2(ROOT / source, target)


def patch_tree(tree, revision):
    if not (tree / MODULE / "m68kemu.conf").is_file():
        raise RuntimeError(f"{tree} is not an AROS source tree with {MODULE}")
    if (tree / MODULE / "m68kemu_provider.c").exists():
        raise RuntimeError(f"{tree} already has the chipset provider")
    known = subprocess.run(["git", "-C", str(tree), "diff", "--quiet", revision, "--", MODULE],
                           capture_output=True)
    if known.returncode != 0:
        print(f"Note: the patch was made for AROS {revision[:10]}; {MODULE} here differs or "
              "cannot be compared. Trying anyway.", file=sys.stderr)
    integrate(tree)
    print(f"Patched {tree / MODULE}. Undo: git checkout -- {MODULE} && git clean -fd {MODULE}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--aros-source", type=Path, default=ROOT / ".work/aros-source",
                        help="AROS checkout containing the pinned revision (default: fetched copy)")
    parser.add_argument("--into", type=Path, metavar="AROS_SOURCE",
                        help="patch this AROS source tree instead of a private copy")
    args = parser.parse_args()
    revision = pinned_revision()
    if args.into is not None:
        patch_tree(args.into.resolve(strict=True), revision)
        return
    source = args.aros_source.resolve(strict=True)
    moira = source / MODULE / "Moira"
    moira_revision = git(source, "rev-parse", f"{revision}:{MODULE}/Moira")
    if git(moira, "rev-parse", "HEAD") != moira_revision:
        raise RuntimeError("The read-only Moira checkout does not match the pinned module")
    pristine, overlay = WORK / "pristine", WORK / "source"
    marker = WORK / "pristine.rev"
    identity = f"{revision} {moira_revision}\n"
    if not marker.exists() or marker.read_text() != identity:
        marker.unlink(missing_ok=True)
        shutil.rmtree(pristine, ignore_errors=True)
        pristine.mkdir(parents=True)
        archive(source, revision, MODULE, "", pristine)
        archive(moira, moira_revision, "Moira", f"{MODULE}/Moira/", pristine)
        marker.write_text(identity)
    shutil.rmtree(overlay, ignore_errors=True)
    shutil.copytree(pristine, overlay)
    integrate(overlay)
    (WORK / "sources.json").write_text(json.dumps({
        "aros_revision": revision, "moira_revision": moira_revision,
        "read_only_source": str(source), "overlay": str(overlay),
    }, indent=2) + "\n")
    print(overlay)


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, subprocess.CalledProcessError) as error:
        print(f"prepare-m68kemu: {error}", file=sys.stderr)
        raise SystemExit(1)
